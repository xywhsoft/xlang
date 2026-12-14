/* Standalone bounded native fixture. Input is faked; no user input is sent. */
#include "../include/xbot_win.h"
#include <stdio.h>
#include <string.h>

static HWND fake_foreground;
static UINT fake_limit = 99;
static INPUT events[16];
static unsigned event_count;
static BOOL WINAPI fake_cursor(int x, int y) { (void)x; (void)y; return TRUE; }
static HWND WINAPI fake_foreground_window(void) { return fake_foreground; }
static UINT WINAPI fake_send(UINT n, LPINPUT input, int size) {
    UINT i, accepted = n < fake_limit ? n : fake_limit;
    if (size != sizeof(INPUT)) return 0;
    for (i = 0; i < accepted && event_count < 16; ++i) events[event_count++] = input[i];
    return accepted;
}
#define SetCursorPos fake_cursor
#define GetForegroundWindow fake_foreground_window
#define SendInput fake_send
#include "../native/xbot_win.c"
#undef SetCursorPos
#undef GetForegroundWindow
#undef SendInput

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static LRESULT CALLBACK window_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(w, m, wp, lp);
}
int main(void) {
    WNDCLASSW wc; HWND win; HDC dc; RECT r, roi;
    xbot_win_device dev = {0}, desk = {0}; xbot_win_error err;
    unsigned char pixels[24];
    const uint16_t text[] = { 'A', 0xd83d, 0xde00 };
    const uint16_t invalid[] = { 0xd800, 'A' };
    memset(&wc, 0, sizeof(wc)); wc.lpfnWndProc = window_proc;
    wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"xbot_win_test_fixture";
    CHECK(RegisterClassW(&wc));
    win = CreateWindowExW(0, wc.lpszClassName, L"xbot fixture", WS_OVERLAPPEDWINDOW,
                          80, 80, 160, 120, NULL, NULL, wc.hInstance, NULL);
    CHECK(win != NULL);
    ShowWindow(win, SW_SHOWNOACTIVATE); UpdateWindow(win);
    CHECK(xbot_win_open_desktop(&desk, &err) == XBOT_WIN_OK);
    CHECK(xbot_win_bounds(&desk, &r, &err) == XBOT_WIN_OK && r.right > r.left);
    roi.left = r.left; roi.top = r.top; roi.right = r.left + 1; roi.bottom = r.top + 1;
    CHECK(xbot_win_capture(&desk, roi, XBOT_WIN_BGRA, pixels, sizeof(pixels), 4, &err) == XBOT_WIN_OK && pixels[3] == 255);
    CHECK(xbot_win_open_window(&dev, win, &err) == XBOT_WIN_OK);
    CHECK(xbot_win_open_window(&dev, NULL, &err) == XBOT_WIN_ARGUMENT);
    CHECK(dev.hwnd == win);
    CHECK(xbot_win_bounds(&dev, &r, &err) == XBOT_WIN_OK && r.right >= 2 && r.bottom >= 2);
    dc = GetDC(win); CHECK(dc != NULL);
    CHECK(SetPixel(dc, 0, 0, RGB(17, 34, 51)) != CLR_INVALID);
    CHECK(SetPixel(dc, 1, 0, RGB(68, 85, 102)) != CLR_INVALID);
    CHECK(SetPixel(dc, 0, 1, RGB(119, 136, 153)) != CLR_INVALID);
    CHECK(SetPixel(dc, 1, 1, RGB(170, 187, 204)) != CLR_INVALID);
    CHECK(GdiFlush()); ReleaseDC(win, dc);
    roi.left = 0; roi.top = 0; roi.right = 2; roi.bottom = 2;
    memset(pixels, 0xaa, sizeof(pixels));
    CHECK(xbot_win_capture(&dev, roi, XBOT_WIN_BGRA, pixels, 20, 12, &err) == XBOT_WIN_OK);
    CHECK(pixels[0] == 51 && pixels[1] == 34 && pixels[2] == 17 && pixels[3] == 255);
    CHECK(pixels[12] == 153 && pixels[13] == 136 && pixels[14] == 119 && pixels[15] == 255);
    CHECK(pixels[8] == 0xaa && pixels[11] == 0xaa && pixels[20] == 0xaa);
    CHECK(xbot_win_capture(&dev, roi, XBOT_WIN_RGBA, pixels, 20, 12, &err) == XBOT_WIN_OK);
    CHECK(pixels[0] == 17 && pixels[1] == 34 && pixels[2] == 51 && pixels[3] == 255);
    memset(pixels, 0xaa, sizeof(pixels));
    CHECK(xbot_win_capture(&dev, roi, XBOT_WIN_RGBA, pixels, 19, 12, &err) == XBOT_WIN_BUFFER && pixels[0] == 0xaa);
    CHECK(xbot_win_capture(&dev, roi, XBOT_WIN_RGBA, pixels, SIZE_MAX, SIZE_MAX, &err) == XBOT_WIN_BUFFER && pixels[0] == 0xaa);
    roi.left = -1; CHECK(xbot_win_capture(&dev, roi, XBOT_WIN_BGRA, pixels, sizeof(pixels), 12, &err) == XBOT_WIN_BOUNDS);
    fake_foreground = NULL;
    CHECK(xbot_win_key(&dev, 65, 1, 0, &err) == XBOT_WIN_NOT_FOREGROUND);
    fake_foreground = win;
    CHECK(xbot_win_mouse(&dev, 0, 0, XBOT_WIN_LEFT_DOWN, 0, &err) == XBOT_WIN_OK && err.completed == 2);
    CHECK(event_count == 1 && events[0].mi.dwFlags == MOUSEEVENTF_LEFTDOWN);
    CHECK(xbot_win_key(&dev, 65, 0, 1, &err) == XBOT_WIN_OK);
    CHECK(events[1].ki.dwFlags == (KEYEVENTF_KEYUP | KEYEVENTF_EXTENDEDKEY));
    CHECK(xbot_win_text(&dev, invalid, 2, &err) == XBOT_WIN_ARGUMENT && event_count == 2);
    CHECK(xbot_win_text(&dev, text, 3, &err) == XBOT_WIN_OK && err.completed == 3 && event_count == 8);
    CHECK(events[2].ki.wScan == 'A' && events[3].ki.dwFlags == (KEYEVENTF_UNICODE | KEYEVENTF_KEYUP));
    fake_limit = 0;
    CHECK(xbot_win_mouse(&dev, 0, 0, XBOT_WIN_LEFT_UP, 0, &err) == XBOT_WIN_PARTIAL && err.completed == 1);
    fake_limit = 1;
    CHECK(xbot_win_text(&dev, text, 3, &err) == XBOT_WIN_PARTIAL && err.completed == 0);
    CHECK(DestroyWindow(win));
    CHECK(xbot_win_bounds(&dev, &r, &err) == XBOT_WIN_WINDOW_GONE);
    xbot_win_close(&dev); xbot_win_close(&desk);
    CHECK(xbot_win_bounds(&dev, &r, &err) == XBOT_WIN_NOT_BOUND);
    CHECK(UnregisterClassW(wc.lpszClassName, wc.hInstance));
    puts("xbot Windows fixture passed"); return 0;
}
