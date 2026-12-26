#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>
#include <thread>

thread_local size_t sciter_active_callbacks = 0;

#if defined(_WIN32) && !defined(XL_SCITER_TEST_STANDARD)
static unsigned translations;
static SBOOL SCAPI translate(MSG *message)
{
    assert(message);
    ++translations;
    return TRUE;
}
#endif

int main(int argc, char **argv)
{
    assert(argc == 3);
    auto *window = static_cast<Window *>(open_window(argv[1], 360, 160));
    assert(window);
    unsigned count = 0;
    int quit = 0;
    int status = 0;
    std::thread other([&] { status = pump_messages(window, 3, &count, &quit); });
    other.join();
    assert(status == XL_SCITER_BUSY && !count && !quit);
#ifdef _WIN32
#ifndef XL_SCITER_TEST_STANDARD
    // A hidden helper does not own the thread's application loop.
    void *helper = open_window(argv[1], 180, 100);
    assert(helper);
    close_window(helper);
    MSG stale = {};
    assert(!PeekMessageW(&stale, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
#endif
    HWND child = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | BS_AUTOCHECKBOX,
                                 0, 0, 10, 10, window->handle, nullptr, nullptr, nullptr);
    HWND peer = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 10, 10,
                                nullptr, nullptr, nullptr, nullptr);
    assert(child && peer);
    assert(PostMessageW(peer, WM_APP + 3, 41, 0));
    assert(PostMessageW(child, BM_SETCHECK, BST_CHECKED, 0));
#ifndef XL_SCITER_TEST_STANDARD
    const auto *old = window->api;
    ISciterAPI hooked = *old;
    hooked.SciterTranslateMessage = translate;
    window->api = &hooked;
#endif
    assert(pump_messages(window, 64, &count, &quit) == HV_OK);
    assert(count > 0 && count <= 64 && !quit);
    assert(SendMessageW(child, BM_GETCHECK, 0, 0) == BST_CHECKED);
#ifndef XL_SCITER_TEST_STANDARD
    assert(translations == count);
    window->api = old;
#endif
    MSG message = {};
    assert(PeekMessageW(&message, peer, WM_APP + 3, WM_APP + 3, PM_REMOVE));
    assert(message.hwnd == peer && message.message == WM_APP + 3 && message.wParam == 41);
    count = 0;
    PostQuitMessage(37);
    assert(pump_messages(window, 64, &count, &quit) == HV_OK && quit);
    assert(PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE));
    assert(message.message == WM_QUIT && message.wParam == 37);
    assert(DestroyWindow(child) && DestroyWindow(peer));
#else
    assert(pump_messages(window, 3, &count, &quit) == XL_SCITER_UNSUPPORTED);
#endif
    close_window(window);
#if defined(_WIN32) && !defined(XL_SCITER_TEST_STANDARD)
    assert(!PeekMessageW(&stale, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE));
#endif
    auto *out = std::fopen(argv[2], "w");
    assert(out && std::fprintf(out, "Sciter message ownership and thread checks ok\n") > 0);
    assert(!std::fclose(out));
}
