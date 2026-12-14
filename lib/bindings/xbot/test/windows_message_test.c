/* Self-contained hidden Unicode fixture. Never posts to a user window. */
#include "../include/xbot_win_message.h"
#include <stdio.h>
#include <string.h>

static HWND fixture;
static int allowance = -1;
static BOOL WINAPI fixture_post(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (hwnd != fixture) { SetLastError(ERROR_ACCESS_DENIED); return FALSE; }
    if (allowance == 0) { SetLastError(ERROR_NOT_ENOUGH_QUOTA); return FALSE; }
    if (allowance > 0) --allowance;
    return PostMessageW(hwnd, msg, wp, lp);
}
#define PostMessageW fixture_post
#include "../native/xbot_win_message.c"
#undef PostMessageW

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); return 1; } } while (0)
typedef struct event { UINT msg; WPARAM wp; LPARAM lp; } event;
static event events[128];
static unsigned int count;
static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) ||
        msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) {
        if (count < sizeof(events) / sizeof(events[0])) {
            events[count].msg = msg; events[count].wp = wp; events[count].lp = lp; ++count;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
/* Bounded draining, no waits, no TranslateMessage and no other windows. */
static void drain(void) {
    MSG m; unsigned int i;
    for (i = 0; i < 128 && PeekMessageW(&m, fixture, 0, 0, PM_REMOVE); ++i) DispatchMessageW(&m);
}
static int xcoord(LPARAM lp) { return (short)LOWORD(lp); }
static int ycoord(LPARAM lp) { return (short)HIWORD(lp); }
int main(void) {
    WNDCLASSW wc; xbot_wm_device d = {0}; xbot_wm_result r; POINT pt, cursor_before, cursor_after;
    HWND foreground_before, focus_before; DWORD lp;
    const uint16_t text[] = { 'A', 0xd83d, 0xde00 };
    const uint16_t invalid[] = { 'A', 0xd800, 'B' };
    memset(&wc, 0, sizeof(wc)); wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"xbot_wm_hidden_fixture";
    CHECK(RegisterClassW(&wc));
    fixture = CreateWindowExW(0, wc.lpszClassName, L"fixture", WS_OVERLAPPEDWINDOW,
                              70, 90, 320, 240, NULL, NULL, wc.hInstance, NULL);
    CHECK(fixture && !IsWindowVisible(fixture) && IsWindowUnicode(fixture));
    foreground_before = GetForegroundWindow(); focus_before = GetFocus(); CHECK(GetCursorPos(&cursor_before));
    CHECK(xbot_wm_open(&d, fixture, &r) == XBOT_WM_OK && r.delivered == 0);
    CHECK(xbot_wm_open(&d, NULL, &r) == XBOT_WM_ARGUMENT && d.hwnd == fixture);
    CHECK(xbot_wm_mouse(&d, -1, 2, XBOT_WM_MOVE, 0, &r) == XBOT_WM_BOUNDS);
    CHECK(xbot_wm_mouse(&d, 400, 2, XBOT_WM_MOVE, 0, &r) == XBOT_WM_BOUNDS);
    CHECK(xbot_wm_mouse(&d, 2, 3, XBOT_WM_LEFT_UP, 0, &r) == XBOT_WM_STATE);
    CHECK(xbot_wm_key(&d, VK_SHIFT, 1, 0, &r) == XBOT_WM_OK && r.delivered == 1);
    CHECK(xbot_wm_key(&d, VK_LSHIFT, 1, 0, &r) == XBOT_WM_STATE);
    CHECK(xbot_wm_mouse(&d, 2, 3, XBOT_WM_LEFT_DOWN, 0, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_mouse(&d, 3, 4, XBOT_WM_LEFT_DOWN, 0, &r) == XBOT_WM_STATE);
    CHECK(xbot_wm_mouse(&d, 4, 5, XBOT_WM_MOVE, 0, &r) == XBOT_WM_OK);
    pt.x = 6; pt.y = 7; CHECK(ClientToScreen(fixture, &pt));
    CHECK(xbot_wm_mouse(&d, 6, 7, XBOT_WM_WHEEL, -120, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_mouse(&d, 8, 9, XBOT_WM_LEFT_UP, 0, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_key(&d, VK_SHIFT, 0, 0, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_key(&d, VK_RIGHT, 1, 1, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_key(&d, VK_RIGHT, 1, 1, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_key(&d, VK_RIGHT, 0, 0, &r) == XBOT_WM_STATE);
    CHECK(xbot_wm_key(&d, VK_RIGHT, 0, 1, &r) == XBOT_WM_OK);
    CHECK(xbot_wm_key(&d, VK_MENU, 1, 0, &r) == XBOT_WM_ARGUMENT);
    CHECK(xbot_wm_text(&d, invalid, 3, &r) == XBOT_WM_ARGUMENT && r.delivered == 0);
    CHECK(xbot_wm_text(&d, text, 3, &r) == XBOT_WM_OK && r.delivered == 3);
    CHECK(count == 0); /* queue accepted, procedure has not processed */
    drain(); CHECK(count == 12);
    CHECK(events[0].msg == WM_KEYDOWN && events[0].wp == VK_SHIFT);
    CHECK(events[1].msg == WM_LBUTTONDOWN && events[1].wp == (MK_LBUTTON | MK_SHIFT));
    CHECK(xcoord(events[1].lp) == 2 && ycoord(events[1].lp) == 3);
    CHECK(events[2].msg == WM_MOUSEMOVE && events[2].wp == (MK_LBUTTON | MK_SHIFT));
    CHECK(events[3].msg == WM_MOUSEWHEEL && LOWORD(events[3].wp) == (MK_LBUTTON | MK_SHIFT));
    CHECK((short)HIWORD(events[3].wp) == -120 && xcoord(events[3].lp) == pt.x && ycoord(events[3].lp) == pt.y);
    CHECK(events[4].msg == WM_LBUTTONUP && events[4].wp == MK_SHIFT);
    CHECK(events[5].msg == WM_KEYUP && (((DWORD)events[5].lp >> 30) & 3u) == 3);
    lp = (DWORD)events[6].lp;
    CHECK(events[6].msg == WM_KEYDOWN && LOWORD(lp) == 1 && ((lp >> 16) & 255u) != 0 && (lp & (1u << 24)) && !(lp & (1u << 30)));
    CHECK(events[7].msg == WM_KEYDOWN && ((DWORD)events[7].lp & (1u << 30)));
    CHECK(events[8].msg == WM_KEYUP && (((DWORD)events[8].lp >> 30) & 3u) == 3 && ((DWORD)events[8].lp & (1u << 24)));
    CHECK(events[9].msg == WM_CHAR && events[9].wp == 'A' && events[10].wp == 0xd83d && events[11].wp == 0xde00);
    allowance = 0;
    CHECK(xbot_wm_mouse(&d, 1, 1, XBOT_WM_RIGHT_DOWN, 0, &r) == XBOT_WM_SYSTEM && r.win32 == ERROR_NOT_ENOUGH_QUOTA && r.delivered == 0);
    CHECK(xbot_wm_key(&d, 'A', 1, 0, &r) == XBOT_WM_SYSTEM && !d.keys['A']);
    allowance = 2;
    CHECK(xbot_wm_text(&d, text, 3, &r) == XBOT_WM_PARTIAL && r.delivered == 2 && r.win32 == ERROR_NOT_ENOUGH_QUOTA);
    CHECK(count == 12); drain(); CHECK(count == 14 && events[13].wp == 0xd83d);
    allowance = -1;
    CHECK(xbot_wm_mouse(&d, 1, 1, XBOT_WM_RIGHT_UP, 0, &r) == XBOT_WM_STATE);
    CHECK(GetForegroundWindow() == foreground_before && GetFocus() == focus_before);
    CHECK(GetCursorPos(&cursor_after) && cursor_before.x == cursor_after.x && cursor_before.y == cursor_after.y);
    CHECK(DestroyWindow(fixture));
    CHECK(xbot_wm_key(&d, 'A', 1, 0, &r) == XBOT_WM_WINDOW_GONE && r.delivered == 0);
    xbot_wm_close(&d);
    CHECK(xbot_wm_text(&d, text, 3, &r) == XBOT_WM_NOT_BOUND);
    CHECK(UnregisterClassW(wc.lpszClassName, wc.hInstance));
    puts("xbot message fixture passed"); return 0;
}
