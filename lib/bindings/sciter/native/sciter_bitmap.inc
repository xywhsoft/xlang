// Standard ABI 10 only. Classic SXM_SIZE and SXM_PAINT have different layouts.
#include "../include/sciter_bitmap_abi.h"
#include "../include/sciter_binding_abi.h"

#ifdef XL_SERVICE_BUILD_DLL
#define BITMAP_EXPORT extern "C" __declspec(dllexport)
#else
#define BITMAP_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {

bool bitmap_size_valid(unsigned width, unsigned height)
{
    return width && height && width <= 16384 && height <= 16384 && width * height <= (1u << 24);
}

struct BitmapHost {
    const ISciterAPI *api;
    BitmapHost *pending_next = nullptr;
    std::thread::id owner = std::this_thread::get_id();
    std::vector<unsigned char> pixels;
    unsigned width = 0, height = 0;

    // Like the SDK's sciter::lite, use a stable private address as the view id.
    HWINDOW id() { return reinterpret_cast<HWINDOW>(this); }

    template<class Message>
    int send(Message message)
    {
        return api->SciterProcX(id(), &message.header) ? 1 : 0;
    }

    int resize(unsigned w, unsigned h)
    {
        if (!bitmap_size_valid(w, h)) return XL_SCITER_BAD_INPUT;
        if (w == width && h == height) return 1;
        try {
            // The engine borrows the surface until another SIZE or DESTROY.
            // Keep the old storage alive while it processes the new message.
            std::vector<unsigned char> next(size_t(w) * h * 4);
            SL_SURFACE target{};
            target.bitmap.pixels = next.data();
            target.bitmap.stride = w * 4;
            if (!send(SCITER_X_MSG_SIZE(w, h, target))) return 0;
            pixels.swap(next);
            width = w;
            height = h;
            return 1;
        } catch (...) {
            return XL_SCITER_NO_MEMORY;
        }
    }
};

BitmapHost *bitmap_host(void *handle)
{
    auto *host = static_cast<BitmapHost *>(handle);
    return host && host->owner == std::this_thread::get_id() ? host : nullptr;
}

// A failed constructor or finalizer has no caller left to retry DESTROY.
// Keep the engine's identity and surface valid without allocating on failure.
// Never drain another GUI thread's list or accept new views while stuck.
thread_local BitmapHost *pending_bitmaps = nullptr;

void discard_bitmap(BitmapHost *host)
{
    if (host->send(SCITER_X_MSG_DESTROY())) {
        delete host;
    } else {
        host->pending_next = pending_bitmaps;
        pending_bitmaps = host;
    }
}

bool retry_bitmaps()
{
    static thread_local bool draining = false;
    if (draining) return false;
    draining = true;
    while (pending_bitmaps) {
        auto *host = pending_bitmaps;
        pending_bitmaps = host->pending_next;
        if (!host->send(SCITER_X_MSG_DESTROY())) {
            host->pending_next = pending_bitmaps;
            pending_bitmaps = host;
            break;
        }
        delete host;
    }
    draining = false;
    return !pending_bitmaps;
}

BitmapHost *create_bitmap(const ISciterAPI *api, unsigned width, unsigned height)
{
    if (!api || !api->SciterProcX || !api->SciterLoadHtml || !retry_bitmaps()) return nullptr;
    auto host = std::make_unique<BitmapHost>();
    host->api = api;
    if (!host->send(SCITER_X_MSG_CREATE(SL_TARGET_BITMAP))) return nullptr;
    if (host->resize(width, height) != 1) {
        discard_bitmap(host.release());
        return nullptr;
    }
    return host.release();
}

} // namespace

BITMAP_EXPORT void *xl_sciter_bitmap_open(const char *path, unsigned width, unsigned height)
{
    if (!path || !*path || !bitmap_size_valid(width, height)) return nullptr;
    try {
        return create_bitmap(load_engine(path), width, height);
    } catch (...) {
        return nullptr;
    }
}

BITMAP_EXPORT void xl_sciter_bitmap_discard(void *handle)
{
    if (auto *host = bitmap_host(handle)) discard_bitmap(host);
}

BITMAP_EXPORT int xl_sciter_bitmap_close(void *handle)
{
    if (!handle) return 1;
    auto *host = bitmap_host(handle);
    if (!host) return XL_SCITER_BUSY;
    if (!host->send(SCITER_X_MSG_DESTROY())) return 0;
    delete host;
    return 1;
}

BITMAP_EXPORT int xl_sciter_bitmap_resize(void *handle, unsigned width, unsigned height)
{
    auto *host = bitmap_host(handle);
    return host ? host->resize(width, height) : XL_SCITER_BUSY;
}

BITMAP_EXPORT int xl_sciter_bitmap_load(void *handle, const char *data, size_t length, const char *url, size_t url_length)
{
    auto *host = bitmap_host(handle);
    if (!host) return XL_SCITER_BUSY;
    if (!length || !document_size_valid(data, length)) return XL_SCITER_BAD_INPUT;
    try {
        std::basic_string<WCHAR> base;
        if (url_length && wide_window_text(url, url_length, base) != HV_OK) return XL_SCITER_BAD_INPUT;
        return host->api->SciterLoadHtml(host->id(), reinterpret_cast<LPCBYTE>(data),
                                         static_cast<UINT>(length), url_length ? base.c_str() : nullptr) ? 1 : 0;
    } catch (...) {
        return XL_SCITER_NO_MEMORY;
    }
}

namespace {

int paint_bitmap(BitmapHost *host, unsigned x, unsigned y, unsigned width, unsigned height,
                 void **data, size_t *length)
{
    if (!data || !length) return XL_SCITER_BAD_INPUT;
    *data = nullptr;
    *length = 0;
    if (!host) return XL_SCITER_BUSY;
    if (!width || !height || x >= host->width || y >= host->height ||
        width > host->width - x || height > host->height - y) return XL_SCITER_BAD_INPUT;
    RECT area{static_cast<int>(x), static_cast<int>(y),
              static_cast<int>(x + width), static_cast<int>(y + height)};
    if (!host->send(SCITER_X_MSG_PAINT(area))) return 0;
    // The target has the full surface stride even when only a tile is painted.
    // Return tightly packed, separately owned rows.
    const size_t stride = size_t(host->width) * 4;
    const size_t row_bytes = size_t(width) * 4;
    auto *out = static_cast<unsigned char *>(std::malloc(row_bytes * height));
    if (!out) return XL_SCITER_NO_MEMORY;
    const auto *first = host->pixels.data() + y * stride + x * 4;
    if (stride == row_bytes) {
        std::memcpy(out, first, row_bytes * height);
    } else {
        for (unsigned row = 0; row < height; ++row)
            std::memcpy(out + row * row_bytes, first + row * stride, row_bytes);
    }
    *data = out;
    *length = row_bytes * height;
    return 1;
}

} // namespace

BITMAP_EXPORT int xl_sciter_bitmap_paint(void *handle, void **data, size_t *length)
{
    auto *host = bitmap_host(handle);
    return paint_bitmap(host, 0, 0, host ? host->width : 0, host ? host->height : 0, data, length);
}

BITMAP_EXPORT int xl_sciter_bitmap_region(void *handle, unsigned x, unsigned y, unsigned width, unsigned height,
                                         void **data, size_t *length)
{
    return paint_bitmap(bitmap_host(handle), x, y, width, height, data, length);
}

BITMAP_EXPORT int xl_sciter_bitmap_resolution(void *handle, unsigned dpi)
{
    auto *host = bitmap_host(handle);
    if (!dpi) return XL_SCITER_BAD_INPUT;
    return host ? host->send(SCITER_X_MSG_RESOLUTION(dpi)) : XL_SCITER_BUSY;
}

BITMAP_EXPORT int xl_sciter_bitmap_heartbeat(void *handle, unsigned ticks)
{
    auto *host = bitmap_host(handle);
    return host ? host->send(SCITER_X_MSG_HEARTBIT(ticks)) : XL_SCITER_BUSY;
}

BITMAP_EXPORT int xl_sciter_bitmap_focus(void *handle, int focused)
{
    auto *host = bitmap_host(handle);
    return host ? host->send(SCITER_X_MSG_FOCUS(focused != 0)) : XL_SCITER_BUSY;
}

BITMAP_EXPORT int xl_sciter_bitmap_key(void *handle, unsigned event, unsigned code, unsigned modifiers)
{
    auto *host = bitmap_host(handle);
    if (event > KEY_CHAR || (modifiers & ~0x7fc3u)) return XL_SCITER_BAD_INPUT;
    if (event == KEY_CHAR && (code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))) return XL_SCITER_BAD_INPUT;
    return host ? host->send(SCITER_X_MSG_KEY(static_cast<KEY_EVENTS>(event), code,
                          static_cast<KEYBOARD_STATES>(modifiers))) : XL_SCITER_BUSY;
}

BITMAP_EXPORT int xl_sciter_bitmap_mouse(void *handle, unsigned event, int x, int y, unsigned buttons, unsigned modifiers)
{
    auto *host = bitmap_host(handle);
    if ((event > MOUSE_IDLE && event != MOUSE_TCLICK && event != MOUSE_CLICK) ||
        buttons > 7 || (modifiers & ~0x7fc3u)) return XL_SCITER_BAD_INPUT;
    return host ? host->send(SCITER_X_MSG_MOUSE(static_cast<MOUSE_EVENTS>(event),
                       static_cast<MOUSE_BUTTONS>(buttons), static_cast<KEYBOARD_STATES>(modifiers),
                       POINT{x, y})) : XL_SCITER_BUSY;
}

#undef BITMAP_EXPORT
