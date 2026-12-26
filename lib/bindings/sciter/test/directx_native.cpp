#include "../native/sciter_legacy.cpp"
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

int main(int argc, char **argv)
{
    assert(argc == 3);
#ifdef _WIN32
    for (int i = 0; i < 4; ++i) {
        auto *w = static_cast<Window *>(open_directx(argv[1], 173, 87, 1));
        assert(w && w->handle);
        HWND hwnd = w->handle;
        assert(set_html(w, "<html style='background:#a42d76'><body style='background:#a42d76'></body></html>"));
        HELEMENT root = nullptr;
        assert(w->api->SciterGetRootElement(hwnd, &root) == SCDOM_OK && root);
        void *held = nullptr;
        assert(hold_dom(w, root, &held) == SCDOM_OK);
        void *data = nullptr;
        size_t length = 0;
        int code = 0;
        std::thread foreign([&] { code = paint_directx(w, held, 1, &data, &length); });
        foreign.join();
        assert(code == XL_SCITER_BUSY);
        {
            WindowCall call(w);
            assert(paint_directx(w, nullptr, 0, &data, &length) == XL_SCITER_BUSY);
        }
        assert(!data && !length);
        for (int mode : {0, 1, 2, 2}) {
            void *item = mode == 1 || (mode == 2 && (i & 1)) ? held : nullptr;
            assert(paint_directx(w, item, mode, &data, &length) == HV_OK);
            assert(data && length == 173 * 87 * 4);
            auto *p = static_cast<unsigned char *>(data);
            for (size_t j = 0; j < length; j += 4)
                assert(p[j] == 0x76 && p[j + 1] == 0x2d && p[j + 2] == 0xa4 && p[j + 3] == 0xff);
            std::free(data);
            data = nullptr;
            length = 0;
        }
        assert(set_html(w, "<html><body>Replacement</body></html>"));
        assert(paint_directx(w, held, 0, &data, &length) == XL_SCITER_CLOSED);
        assert(!data && !length);
        dom_close(held);
        close_window(w);
        assert(!IsWindow(hwnd));
    }
#endif
    auto *out = std::fopen(argv[2], "w");
    assert(out);
    std::fprintf(out, "Sciter DirectX render and ownership ok\n");
    assert(!std::fclose(out));
}
