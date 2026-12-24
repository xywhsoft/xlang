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
    auto *window = static_cast<Window *>(open_window(argv[1], 360, 160));
    assert(window && set_html(window, "<html><body><div style='width:120px;height:32px'></div></body></html>"));
    const auto *api = window->api;
    HELEMENT root = nullptr, body = nullptr, field = nullptr;
    UINT count = 0;
    assert(api->SciterGetRootElement(window->handle, &root) == SCDOM_OK);
    assert(api->SciterGetChildrenCount(root, &count) == SCDOM_OK && count > 0);
    assert(api->SciterGetNthChild(root, count - 1, &body) == SCDOM_OK);
    assert(api->SciterGetNthChild(body, 0, &field) == SCDOM_OK);
    void *element = nullptr;
    assert(hold_dom(window, field, &element) == SCDOM_OK && element);

    window->sorting = true;
    assert(dom_attach_window(element, nullptr) == XL_SCITER_BUSY);
    window->sorting = false;
#ifdef _WIN32
    auto copy = *api;
    copy.SciterAttachHwndToElement = nullptr;
    window->api = &copy;
    assert(dom_attach_window(element, nullptr) == XL_SCITER_UNSUPPORTED);
    window->api = api;

    HWND child = CreateWindowExW(0, L"STATIC", L"Reading", WS_CHILD, 0, 0, 1, 1,
                                 window->handle, nullptr, GetModuleHandleW(nullptr), nullptr);
    assert(child);
    int foreign = 0;
    std::thread other([&] { foreign = dom_attach_window(element, child); });
    other.join();
    assert(foreign == XL_SCITER_BAD_INPUT);
    for (int i = 0; i < 32; ++i) {
        assert(dom_attach_window(element, child) == SCDOM_OK);
        assert(update_window(window) == 0);
        HWND current = nullptr;
        assert(api->SciterGetElementHwnd(field, &current, FALSE) == SCDOM_OK && current == child);
        RECT rect{}, box{};
        assert(GetWindowRect(child, &rect));
        assert(api->SciterGetElementLocation(field, &box, CONTENT_BOX | ROOT_RELATIVE) == SCDOM_OK);
        // Both pinned engines report one more unit at the far edges
        // than the Win32 extent of the hosted control.
        assert(rect.right - rect.left == 120 && rect.bottom - rect.top == 32);
        assert(box.right - box.left == rect.right - rect.left + 1);
        assert(box.bottom - box.top == rect.bottom - rect.top + 1);
        assert(dom_attach_window(element, nullptr) == SCDOM_OK);
        assert(IsWindow(child));
        assert(api->SciterGetElementHwnd(field, &current, FALSE) == SCDOM_OK && current == window->handle);
    }
    assert(DestroyWindow(child));
#else
    assert(dom_attach_window(element, nullptr) == XL_SCITER_UNSUPPORTED);
#endif
    assert(set_html(window, "<html><body>Next</body></html>"));
    assert(dom_attach_window(element, nullptr) == XL_SCITER_CLOSED);
    dom_close(element);
    close_window(window);
    auto *file = std::fopen(argv[2], "w");
    assert(file);
    std::fprintf(file, "Sciter native control layout and lifetime ok\n");
    assert(!std::fclose(file));
}
