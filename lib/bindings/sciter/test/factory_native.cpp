#include "../native/sciter_legacy.cpp"
#include <thread>
#include <d2d1.h>
#include <dwrite.h>
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;
static int visited(const xl_sciter_factory_view *view, void *user)
{
    assert(view && view->object && !view->writing);
    assert(sciter_active_callbacks == 1);
    ++*static_cast<int *>(user);
    return 1;
}

struct Counted : IUnknown {
    ULONG references = 1;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **result) override
    {
        *result = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
    ULONG STDMETHODCALLTYPE Release() override { return --references; }
};

static Counted counted;
static SBOOL SCAPI acquire(IUnknown **result)
{
    assert(result && !*result);
    counted.AddRef();
    *result = &counted;
    return TRUE;
}

static SBOOL SCAPI refused(IUnknown **result)
{
    acquire(result);
    return FALSE;
}

static void check_ownership(Window *window)
{
    const auto *original = window->api;
    ISciterAPI hooks = *original;
    window->api = &hooks;
    int calls = 0;
    hooks.SciterD2DFactory = nullptr;
    assert(visit_factory(window, false, visited, &calls) == XL_SCITER_UNSUPPORTED);
    hooks.SciterD2DFactory = refused;
    assert(visit_factory(window, false, visited, &calls) == XL_SCITER_REJECTED);
    assert(!calls && counted.references == 1);
    hooks.SciterD2DFactory = acquire;
    assert(visit_factory(window, false, visited, &calls) == HV_OK);
    assert(calls == 1 && counted.references == 1);
    auto cancel = [](const xl_sciter_factory_view *, void *) { return 0; };
    assert(visit_factory(window, false, cancel, nullptr) == XL_SCITER_REJECTED);
    assert(!sciter_active_callbacks && counted.references == 1);
    std::thread other([&] {
        assert(visit_factory(window, false, visited, &calls) == XL_SCITER_BUSY);
        assert(render_d2d(window, nullptr) == XL_SCITER_BUSY);
    });
    other.join();
    assert(calls == 1 && counted.references == 1);
    window->api = original;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    auto *w = static_cast<Window *>(open_window(argv[1], 400, 200));
    assert(w);
    check_ownership(w);
    auto *out = std::fopen(argv[2], "w");
    assert(out);
    assert(set_html(w, "<html style='background:#a42d76'><body style='background:#a42d76'></body></html>"));
    w->api->SciterUpdateWindow(w->handle);
    IUnknown *drawing = nullptr, *writing = nullptr;
    assert(w->api->SciterD2DFactory(&drawing) && drawing);
    assert(w->api->SciterDWFactory(&writing) && writing);
    auto *factory = static_cast<ID2D1Factory *>(drawing);
    auto *write = static_cast<IDWriteFactory *>(writing);
    IDWriteFontCollection *fonts = nullptr;
    assert(SUCCEEDED(write->GetSystemFontCollection(&fonts)) && fonts);
    float dx = 0, dy = 0;
    factory->GetDesktopDpi(&dx, &dy);
    std::fprintf(out, "Font families %u dpi %g %g\n", fonts->GetFontFamilyCount(), dx, dy);
    fonts->Release();
    std::fflush(out);

    // Bind a top-down 32-bit DIB. Sciter manages the drawing session.
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO bitmap = {};
    bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmap.bmiHeader.biPlanes = 1;
    bitmap.bmiHeader.biBitCount = 32;
    bitmap.bmiHeader.biWidth = 400;
    bitmap.bmiHeader.biHeight = -200;
    void *bits = nullptr;
    HBITMAP buffer = CreateDIBSection(dc, &bitmap, DIB_RGB_COLORS, &bits, nullptr, 0);
    assert(dc && buffer && bits);
    auto old = SelectObject(dc, buffer);

    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ID2D1DCRenderTarget *rt = nullptr;
    assert(SUCCEEDED(factory->CreateDCRenderTarget(&props, &rt)) && rt);
    RECT box = {0, 0, 400, 200};
    assert(SUCCEEDED(rt->BindDC(dc, &box)));
    assert(render_d2d(w, nullptr) == XL_SCITER_BAD_INPUT);
    assert(render_d2d(w, rt) == HV_OK);
    GdiFlush();
    for (int y = 20; y < 64; ++y)
        for (int x = 24; x < 96; ++x)
            assert(static_cast<unsigned *>(bits)[y * 400 + x] == 0xFFA42D76);
    std::fprintf(out, "Sciter Direct2D 3168 pixels and factory ownership ok\n");
    std::fflush(out);

    rt->Release();
    SelectObject(dc, old);
    DeleteObject(buffer);
    DeleteDC(dc);
    drawing->Release();
    writing->Release();
    close_window(w);
    assert(!std::fclose(out));
}
