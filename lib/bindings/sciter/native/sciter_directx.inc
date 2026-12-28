#ifdef _WIN32
template<class T>
struct DxRef {
    T *p = nullptr;
    DxRef() = default;
    DxRef(const DxRef &) = delete;
    DxRef &operator=(const DxRef &) = delete;
    ~DxRef() { if (p) p->Release(); }
};

struct DxDevice {
    DxRef<ID3D11Device> device;
    DxRef<ID3D11DeviceContext> context;
    unsigned width = 0, height = 0;
};

static bool dx_texture(ID3D11Device *device, unsigned width, unsigned height, ID3D11Texture2D **target)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = desc.MipLevels = desc.ArraySize = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, target));
}

static int dx_copy(const DxDevice &frame, ID3D11Texture2D *target, unsigned x, unsigned y,
                   unsigned width, unsigned height, bool bottom_up, void **data, size_t *length)
{
    D3D11_TEXTURE2D_DESC desc{};
    target->GetDesc(&desc);
    if (desc.Width != frame.width || desc.Height != frame.height ||
        desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM || desc.SampleDesc.Count != 1) return XL_SCITER_REJECTED;
    if (!width || !height || x >= desc.Width || y >= desc.Height ||
        width > desc.Width - x || height > desc.Height - y) return XL_SCITER_BAD_INPUT;
    // The standard ABI 10 texture has a bottom-left origin. Translate the
    // crop into texture space before copying, then restore top-first rows.
    if (bottom_up) y = desc.Height - y - height;
    desc.Width = width;
    desc.Height = height;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = 0;
    desc.MiscFlags = 0;
    DxRef<ID3D11Texture2D> copy;
    if (FAILED(frame.device.p->CreateTexture2D(&desc, nullptr, &copy.p))) return XL_SCITER_REJECTED;
    // Transfer only the requested rows and columns. Mapped rows may be padded.
    D3D11_BOX box{x, y, 0, x + width, y + height, 1};
    frame.context.p->CopySubresourceRegion(copy.p, 0, 0, 0, 0, target, 0, &box);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(frame.context.p->Map(copy.p, 0, D3D11_MAP_READ, 0, &mapped))) return XL_SCITER_REJECTED;
    size_t row = static_cast<size_t>(desc.Width) * 4;
    size_t bytes = row * desc.Height;
    auto *pixels = static_cast<unsigned char *>(std::malloc(bytes));
    if (pixels) {
        auto *source = static_cast<const unsigned char *>(mapped.pData);
        for (size_t i = 0; i < desc.Height; ++i) {
            size_t index = bottom_up ? desc.Height - 1 - i : i;
            std::memcpy(pixels + i * row, source + index * mapped.RowPitch, row);
        }
    }
    frame.context.p->Unmap(copy.p, 0);
    if (!pixels) return XL_SCITER_NO_MEMORY;
    *data = pixels;
    *length = bytes;
    return HV_OK;
}
#endif

#if defined(_WIN32) && !defined(SCITER_STANDARD)
// The DXGI swap chain belongs to the view. The engine must see WM_DESTROY
// before the last Direct3D reference is released.
struct DirectXFrame : DxDevice {
    DxRef<IDXGISwapChain> swap;
};

LRESULT CALLBACK dx_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    // Unlike an ordinary Sciter child, this HWND exists before its engine.
    auto *api = static_cast<const ISciterAPI *>(GetPropW(hwnd, child_api_key));
    if (api) {
        SBOOL handled = FALSE;
        LRESULT result = api->SciterProcND(hwnd, message, wparam, lparam, &handled);
        if (message == WM_NCDESTROY) RemovePropW(hwnd, child_api_key);
        if (handled) return result;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static HWND dx_window(int width, int height)
{
    WNDCLASSW cls{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            child_api_key, &cls.hInstance)) return nullptr;
    cls.lpszClassName = L"xl.sciter.legacy.directx";
    cls.lpfnWndProc = dx_proc;
    if (!RegisterClassW(&cls)) {
        WNDCLASSW existing{};
        if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS ||
            !GetClassInfoW(cls.hInstance, cls.lpszClassName, &existing) ||
            existing.lpfnWndProc != cls.lpfnWndProc) return nullptr;
    }
    return CreateWindowExW(WS_EX_TOOLWINDOW, cls.lpszClassName, L"", WS_POPUP, 0, 0, width, height,
                           nullptr, nullptr, cls.hInstance, nullptr);
}

static bool dx_create(DirectXFrame &frame, HWND hwnd, int driver)
{
    // Keep D3D11 optional for users of the regular window APIs.
    static HMODULE library = LoadLibraryExW(L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto address = library ? GetProcAddress(library, "D3D11CreateDeviceAndSwapChain") : nullptr;
    if (!address) return false;
    decltype(&D3D11CreateDeviceAndSwapChain) create;
    static_assert(sizeof(address) == sizeof(create));
    std::memcpy(&create, &address, sizeof(create));
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = frame.width;
    desc.BufferDesc.Height = frame.height;
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 1;
    desc.OutputWindow = hwnd;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    auto type = driver == 1 ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE;
    return SUCCEEDED(create(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                            nullptr, 0, D3D11_SDK_VERSION, &desc, &frame.swap.p,
                            &frame.device.p, nullptr, &frame.context.p));
}

#endif

void *open_directx(const char *path, int width, int height, int driver)
{
#if defined(_WIN32) && !defined(SCITER_STANDARD)
    try {
        const auto *api = load_engine(path);
        if (!api || !api->SciterProcND || !api->SciterCreateOnDirectXWindow ||
            !api->SciterRenderOnDirectXWindow || !api->SciterRenderOnDirectXTexture) return nullptr;
        auto window = std::make_unique<Window>();
        window->api = api;
        window->directx = std::make_shared<DirectXFrame>();
        auto &frame = *window->directx;
        frame.width = static_cast<UINT>(width);
        frame.height = static_cast<UINT>(height);
        HWND hwnd = dx_window(width, height);
        if (!hwnd) return nullptr;
        std::unique_ptr<std::remove_pointer_t<HWND>, decltype(&DestroyWindow)> owned(hwnd, DestroyWindow);
        if (!dx_create(frame, hwnd, driver) ||
            !SetPropW(hwnd, child_api_key, const_cast<ISciterAPI *>(api)) ||
            !api->SciterCreateOnDirectXWindow(hwnd, frame.swap.p)) {
            return nullptr;
        }
        window->handle = hwnd;
        api->SciterSetCallback(hwnd, on_engine_notification, window.get());
        owned.release();
        return window.release();
    } catch (...) {
        return nullptr;
    }
#else
    (void)path;
    (void)width;
    (void)height;
    (void)driver;
    return nullptr;
#endif
}

int paint_directx(void *opaque, void *element, int mode, void **data, size_t *length)
{
    auto *window = static_cast<Window *>(opaque);
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#if defined(_WIN32) && !defined(SCITER_STANDARD)
    if (!window->directx) return XL_SCITER_UNSUPPORTED;
    if (sciter_active_callbacks || window->active_calls || window->loading_document) return XL_SCITER_BUSY;
    DomHandle *held = element ? dom_handle(element) : nullptr;
    if (held && (held->retiring || !held->owner)) return XL_SCITER_CLOSED;
    if (held && (!held->element || held->owner != window)) return XL_SCITER_BAD_INPUT;
    DomCall call(window, held);
    const auto *api = window->api;
    HELEMENT node = held ? static_cast<HELEMENT>(held->native) : nullptr;
    auto &frame = *window->directx;
    DxRef<ID3D11Texture2D> target;
    bool ok;
    if (mode == 2) {
        if (!dx_texture(frame.device.p, frame.width, frame.height, &target.p)) return XL_SCITER_REJECTED;
        DxRef<IDXGISurface> surface;
        if (FAILED(target.p->QueryInterface(IID_PPV_ARGS(&surface.p)))) return XL_SCITER_REJECTED;
        ok = api->SciterRenderOnDirectXTexture(window->handle, node, surface.p) != 0;
    } else {
        // ABI 9 returns FALSE for a null element on the swap-chain path.
        if (!node && (api->SciterGetRootElement(window->handle, &node) != SCDOM_OK || !node))
            return XL_SCITER_REJECTED;
        if (FAILED(frame.swap.p->GetBuffer(0, IID_PPV_ARGS(&target.p)))) return XL_SCITER_REJECTED;
        ok = api->SciterRenderOnDirectXWindow(window->handle, node, mode == 1) != 0;
    }
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!ok) return XL_SCITER_REJECTED;
    int status = dx_copy(frame, target.p, 0, 0, frame.width, frame.height, false, data, length);
    if (status == HV_OK && mode != 2 && IsWindowVisible(window->handle) &&
        FAILED(frame.swap.p->Present(0, 0))) {
        std::free(*data);
        *data = nullptr;
        *length = 0;
        return XL_SCITER_REJECTED;
    }
    return status;
#else
    (void)element;
    (void)mode;
    (void)data;
    (void)length;
    return XL_SCITER_UNSUPPORTED;
#endif
}
