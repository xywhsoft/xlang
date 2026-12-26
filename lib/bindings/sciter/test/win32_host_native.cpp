// Build once per SDK. The borrowed parent belongs to this thread.
#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif
#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

int main(int argc, char **argv)
{
    assert(argc == 3);
    auto *out = std::fopen(argv[2], "w");
    assert(out);
#ifdef _WIN32
    for (int i = 0; i != 8; ++i) {
        auto parent = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 340, 220,
                                      nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        assert(parent);
        void *rejected = nullptr;
        std::thread foreign([&] { rejected = open_child(argv[1], parent, 210, 120, false); });
        foreign.join();
        assert(!rejected);
        bool use_default = false;
#ifndef XL_SCITER_TEST_STANDARD
        use_default = (i & 2) != 0;
#endif
        auto *view = static_cast<Window *>(open_child(argv[1], parent, 210, 120, use_default));
        assert(view && view->embedded && GetParent(view->handle) == parent);
        HWND child = view->handle;
        assert(!(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE));
        assert(set_html(view, "<html><body>Dock A</body></html>"));
        assert(run_window(view) == XL_SCITER_BUSY);
        show_window(view);
        assert(GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE);
        assert(SetWindowPos(child, nullptr, 15, 12, 240, 132, SWP_NOZORDER | SWP_NOACTIVATE));
        RECT area{};
        assert(GetClientRect(child, &area) && area.right == 240 && area.bottom == 132);
        HELEMENT root{};
        assert(view->api->SciterGetRootElement(child, &root) == SCDOM_OK && root);
        void *held = nullptr;
        assert(hold_dom(view, root, &held) == SCDOM_OK && held);
        if (i & 1) {
            assert(DestroyWindow(parent) && !IsWindow(child));
            assert(!view->handle && !set_html(view, "expired"));
            close_window(view);
        } else {
            close_window(view);
            assert(IsWindow(parent) && !IsWindow(child));
            assert(DestroyWindow(parent));
        }
        assert(dom_attach_window(held, nullptr) == XL_SCITER_CLOSED);
        dom_close(held);
        MSG message{};
        assert(!PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
        assert(!open_child(argv[1], parent, 210, 120, false));
    }
#endif
    std::fprintf(out, "Sciter Win32 child ownership ok\n");
    std::fclose(out);
}
