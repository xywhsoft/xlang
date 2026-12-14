/* Deterministic PrintWindow stub; hidden fixture belongs to this process. */
#include "../include/xbot_win_print.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int mode, calls, rect_calls;
static BOOL WINAPI fixture_rect(HWND hwnd, LPRECT rect) {
    if (mode == 4) { SetLastError(ERROR_INVALID_WINDOW_HANDLE); return FALSE; }
    if (!GetClientRect(hwnd, rect)) return FALSE;
    ++rect_calls;
    if (mode == 3 && rect_calls > 1) ++rect->right;
    if (mode == 5) { rect->right = 16385; rect->bottom = 2; }
    if (mode == 6) { rect->right = 16384; rect->bottom = 16384; }
    return TRUE;
}
static BOOL WINAPI fixture_print(HWND hwnd, HDC dc, UINT flags) {
    HBITMAP bitmap;
    BITMAP b;
    RECT r;
    (void)hwnd;
    ++calls;
    if (flags != PW_CLIENTONLY) return FALSE;
    if (mode == 1) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
    if (mode == 2) return TRUE; /* Success without painting is not content proof. */
    bitmap = (HBITMAP)GetCurrentObject(dc, OBJ_BITMAP);
    if (!bitmap || !GetObjectW(bitmap, sizeof(b), &b) || !GetClientRect(hwnd, &r) ||
        b.bmWidth != r.right || b.bmHeight != r.bottom) return FALSE;
    if (SetPixel(dc, 1, 1, RGB(17, 34, 51)) == CLR_INVALID ||
        SetPixel(dc, 2, 1, RGB(68, 85, 102)) == CLR_INVALID ||
        SetPixel(dc, 1, 2, RGB(119, 136, 153)) == CLR_INVALID ||
        SetPixel(dc, 2, 2, RGB(170, 187, 204)) == CLR_INVALID) return FALSE;
    return TRUE;
}
static HBITMAP WINAPI fixture_dib(HDC dc, const BITMAPINFO *info, UINT usage,
                                  VOID **bits, HANDLE section, DWORD offset) {
    if (mode == 7) { SetLastError(ERROR_NOT_ENOUGH_MEMORY); return NULL; }
    return CreateDIBSection(dc, info, usage, bits, section, offset);
}
static BOOL WINAPI fixture_flush(void) {
    if (mode == 8) { SetLastError(ERROR_GEN_FAILURE); return FALSE; }
    return GdiFlush();
}
#define GetClientRect fixture_rect
#define XBOT_PRINT_WINDOW_CALL fixture_print
#define CreateDIBSection fixture_dib
#define GdiFlush fixture_flush
#include "../native/xbot_win_print.c"
#undef GetClientRect
#undef XBOT_PRINT_WINDOW_CALL
#undef CreateDIBSection
#undef GdiFlush

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}
int main(void) {
    WNDCLASSW wc;
    HWND hwnd;
    RECT bounds, roi = {1, 1, 3, 3}, bad;
    xbot_win_print_device dev = {0};
    xbot_win_print_error err;
    unsigned char out[24], untouched[24];
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL);
    wc.lpszClassName = L"xbot_print_test_fixture";
    CHECK(RegisterClassW(&wc));
    hwnd = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW,
                           0, 0, 160, 120, NULL, NULL, wc.hInstance, NULL);
    CHECK(hwnd != NULL);
    CHECK(xbot_win_print_bounds(&dev, &bounds, &err) == XBOT_WIN_PRINT_NOT_BOUND);
    CHECK(xbot_win_print_open(&dev, hwnd, &err) == XBOT_WIN_PRINT_OK);
    CHECK(xbot_win_print_open(&dev, NULL, &err) == XBOT_WIN_PRINT_ARGUMENT && dev.hwnd == hwnd);
    CHECK(xbot_win_print_bounds(&dev, &bounds, &err) == XBOT_WIN_PRINT_OK && bounds.right > 3 && bounds.bottom > 3);
    memset(out, 0xaa, sizeof(out)); memset(untouched, 0xaa, sizeof(untouched));
    rect_calls = calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, 20, 12, &err) == XBOT_WIN_PRINT_OK && calls == 1);
    CHECK(out[0] == 17 && out[1] == 34 && out[2] == 51 && out[3] == 255);
    CHECK(out[4] == 68 && out[5] == 85 && out[6] == 102 && out[7] == 255);
    CHECK(out[12] == 119 && out[13] == 136 && out[14] == 153 && out[15] == 255);
    CHECK(out[16] == 170 && out[17] == 187 && out[18] == 204 && out[19] == 255);
    CHECK(out[8] == 0xaa && out[11] == 0xaa && out[20] == 0xaa);
    memset(out, 0xaa, sizeof(out));
    CHECK(xbot_win_print_capture(&dev, roi, out, 19, 12, &err) == XBOT_WIN_PRINT_BUFFER);
    CHECK(xbot_win_print_capture(&dev, roi, out, SIZE_MAX, SIZE_MAX, &err) == XBOT_WIN_PRINT_BUFFER);
    CHECK(xbot_win_print_capture(&dev, roi, (void *)(uintptr_t)(UINTPTR_MAX - 1), 20, 12, &err) == XBOT_WIN_PRINT_BUFFER);
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 7, &err) == XBOT_WIN_PRINT_BUFFER);
    CHECK(xbot_win_print_capture(&dev, roi, NULL, 0, 0, &err) == XBOT_WIN_PRINT_ARGUMENT);
    bad = roi; bad.left = -1;
    CHECK(xbot_win_print_capture(&dev, bad, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    bad = roi; bad.right = bad.left;
    CHECK(xbot_win_print_capture(&dev, bad, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    bad = roi; bad.right = bounds.right + 1;
    CHECK(xbot_win_print_capture(&dev, bad, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    ++dev.process_id;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_WINDOW_GONE);
    --dev.process_id;
    mode = 1; rect_calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_SYSTEM && err.win32 == ERROR_ACCESS_DENIED);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    mode = 3; rect_calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    mode = 4;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_SYSTEM);
    mode = 5;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    mode = 6;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_BOUNDS);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    mode = 7; rect_calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_SYSTEM && err.win32 == ERROR_NOT_ENOUGH_MEMORY);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    mode = 8; rect_calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_SYSTEM && err.win32 == ERROR_GEN_FAILURE);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    mode = 2; rect_calls = 0;
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_OK);
    CHECK(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 255);
    CHECK(DestroyWindow(hwnd));
    memset(out, 0xaa, sizeof(out));
    CHECK(xbot_win_print_capture(&dev, roi, out, sizeof(out), 12, &err) == XBOT_WIN_PRINT_WINDOW_GONE);
    CHECK(memcmp(out, untouched, sizeof(out)) == 0);
    xbot_win_print_close(&dev); xbot_win_print_close(&dev);
    CHECK(xbot_win_print_bounds(&dev, &bounds, &err) == XBOT_WIN_PRINT_NOT_BOUND);
    CHECK(UnregisterClassW(wc.lpszClassName, wc.hInstance));
    puts("xbot PrintWindow stub fixture passed");
    return 0;
}
