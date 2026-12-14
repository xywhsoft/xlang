#include "../include/xbot_win_message.h"
#include <string.h>
#include <limits.h>
#ifndef MAPVK_VK_TO_VSC
#define MAPVK_VK_TO_VSC 0
#endif

static xbot_wm_status finish(xbot_wm_result *r, xbot_wm_status s, DWORD e, size_t n) {
    if (r) { r->status = s; r->win32 = e; r->delivered = n; }
    return s;
}
static xbot_wm_status live(const xbot_wm_device *d) {
    DWORD pid = 0, tid;
    if (!d) return XBOT_WM_ARGUMENT;
    if (!d->hwnd) return XBOT_WM_NOT_BOUND;
    if (!IsWindow(d->hwnd)) return XBOT_WM_WINDOW_GONE;
    tid = GetWindowThreadProcessId(d->hwnd, &pid);
    return tid && tid == d->thread_id && pid == d->process_id ? XBOT_WM_OK : XBOT_WM_WINDOW_GONE;
}
static xbot_wm_status post(xbot_wm_device *d, UINT msg, WPARAM wp, LPARAM lp,
                           size_t completed, xbot_wm_result *r) {
    xbot_wm_status s = live(d);
    if (s != XBOT_WM_OK) return finish(r, completed ? XBOT_WM_PARTIAL : s, 0, completed);
    SetLastError(0);
    if (!PostMessageW(d->hwnd, msg, wp, lp))
        return finish(r, completed ? XBOT_WM_PARTIAL : XBOT_WM_SYSTEM, GetLastError(), completed);
    return finish(r, XBOT_WM_OK, 0, completed + 1);
}
xbot_wm_status xbot_wm_open(xbot_wm_device *d, HWND hwnd, xbot_wm_result *r) {
    DWORD pid = 0, tid;
    xbot_wm_device tmp;
    if (!d || !hwnd) return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    if (!IsWindow(hwnd)) return finish(r, XBOT_WM_WINDOW_GONE, 0, 0);
    tid = GetWindowThreadProcessId(hwnd, &pid);
    if (!tid || !pid) return finish(r, XBOT_WM_WINDOW_GONE, 0, 0);
    memset(&tmp, 0, sizeof(tmp));
    tmp.hwnd = hwnd; tmp.process_id = pid; tmp.thread_id = tid;
    *d = tmp;
    return finish(r, XBOT_WM_OK, 0, 0);
}
void xbot_wm_close(xbot_wm_device *d) { if (d) memset(d, 0, sizeof(*d)); }

static int is_shift(const xbot_wm_device *d) {
    return d->keys[VK_SHIFT] || d->keys[VK_LSHIFT] || d->keys[VK_RSHIFT];
}
static int is_control(const xbot_wm_device *d) {
    return d->keys[VK_CONTROL] || d->keys[VK_LCONTROL] || d->keys[VK_RCONTROL];
}
static LPARAM coords(int x, int y) {
    return (LPARAM)(DWORD)MAKELONG((WORD)(short)x, (WORD)(short)y);
}
static int fits16(long x) { return x >= -32768L && x <= 32767L; }

xbot_wm_status xbot_wm_mouse(xbot_wm_device *d, int x, int y,
                             xbot_wm_mouse_action action, int delta, xbot_wm_result *r) {
    xbot_wm_status s = live(d);
    RECT rc; POINT p; UINT msg = 0, bit = 0; unsigned int next; WPARAM wp;
    int down = 0, up = 0;
    if (s != XBOT_WM_OK) return finish(r, s, 0, 0);
    if ((action == XBOT_WM_WHEEL && (delta == 0 || delta < -32768 || delta > 32767)) ||
        (action != XBOT_WM_WHEEL && delta != 0)) return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    switch (action) {
    case XBOT_WM_MOVE: msg = WM_MOUSEMOVE; break;
    case XBOT_WM_LEFT_DOWN: msg = WM_LBUTTONDOWN; bit = MK_LBUTTON; down = 1; break;
    case XBOT_WM_LEFT_UP: msg = WM_LBUTTONUP; bit = MK_LBUTTON; up = 1; break;
    case XBOT_WM_RIGHT_DOWN: msg = WM_RBUTTONDOWN; bit = MK_RBUTTON; down = 1; break;
    case XBOT_WM_RIGHT_UP: msg = WM_RBUTTONUP; bit = MK_RBUTTON; up = 1; break;
    case XBOT_WM_MIDDLE_DOWN: msg = WM_MBUTTONDOWN; bit = MK_MBUTTON; down = 1; break;
    case XBOT_WM_MIDDLE_UP: msg = WM_MBUTTONUP; bit = MK_MBUTTON; up = 1; break;
    case XBOT_WM_WHEEL: msg = WM_MOUSEWHEEL; break;
    default: return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    }
    if ((down && (d->buttons & bit)) || (up && !(d->buttons & bit)))
        return finish(r, XBOT_WM_STATE, 0, 0);
    SetLastError(0);
    if (!GetClientRect(d->hwnd, &rc)) return finish(r, XBOT_WM_SYSTEM, GetLastError(), 0);
    if (x < 0 || y < 0 || x >= rc.right || y >= rc.bottom || !fits16(x) || !fits16(y))
        return finish(r, XBOT_WM_BOUNDS, 0, 0);
    p.x = x; p.y = y;
    if (action == XBOT_WM_WHEEL) {
        SetLastError(0);
        if (!ClientToScreen(d->hwnd, &p)) return finish(r, XBOT_WM_SYSTEM, GetLastError(), 0);
        if (!fits16(p.x) || !fits16(p.y)) return finish(r, XBOT_WM_BOUNDS, 0, 0);
    }
    next = down ? d->buttons | bit : up ? d->buttons & ~bit : d->buttons;
    wp = (WPARAM)(next | (is_shift(d) ? MK_SHIFT : 0) | (is_control(d) ? MK_CONTROL : 0));
    if (action == XBOT_WM_WHEEL) wp |= (WPARAM)(WORD)(short)delta << 16;
    s = post(d, msg, wp, coords((int)p.x, (int)p.y), 0, r);
    if (s == XBOT_WM_OK) d->buttons = next;
    return s;
}

static int mixed_modifier(const xbot_wm_device *d, unsigned int vk) {
    if (vk == VK_SHIFT) return d->keys[VK_LSHIFT] || d->keys[VK_RSHIFT];
    if (vk == VK_LSHIFT || vk == VK_RSHIFT) return d->keys[VK_SHIFT];
    if (vk == VK_CONTROL) return d->keys[VK_LCONTROL] || d->keys[VK_RCONTROL];
    if (vk == VK_LCONTROL || vk == VK_RCONTROL) return d->keys[VK_CONTROL];
    return 0;
}
xbot_wm_status xbot_wm_key(xbot_wm_device *d, unsigned int vk, int down,
                           int extended, xbot_wm_result *r) {
    xbot_wm_status s = live(d); UINT scan; DWORD lp;
    if (s != XBOT_WM_OK) return finish(r, s, 0, 0);
    if (!vk || vk > 255 || (down != 0 && down != 1) || (extended != 0 && extended != 1) ||
        vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_F10 || vk == VK_PACKET)
        return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    if (mixed_modifier(d, vk) || (!down && !d->keys[vk]) ||
        (d->keys[vk] && d->extended[vk] != (unsigned char)extended))
        return finish(r, XBOT_WM_STATE, 0, 0);
    scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, GetKeyboardLayout(d->thread_id));
    if (!scan || scan > 255) return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    lp = 1u | ((DWORD)scan << 16) | (extended ? (1u << 24) : 0u) |
         (d->keys[vk] ? (1u << 30) : 0u) | (!down ? (1u << 31) : 0u);
    s = post(d, down ? WM_KEYDOWN : WM_KEYUP, (WPARAM)vk, (LPARAM)lp, 0, r);
    if (s == XBOT_WM_OK) { d->keys[vk] = (unsigned char)down; d->extended[vk] = (unsigned char)(down ? extended : 0); }
    return s;
}
xbot_wm_status xbot_wm_text(xbot_wm_device *d, const uint16_t *text,
                            size_t units, xbot_wm_result *r) {
    size_t i; xbot_wm_status s = live(d);
    if (s != XBOT_WM_OK) return finish(r, s, 0, 0);
    if ((!text && units) || units > 4096 || !IsWindowUnicode(d->hwnd))
        return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    for (i = 0; i < units; ++i) {
        unsigned int c = text[i];
        if (c >= 0xd800 && c <= 0xdbff) {
            if (++i >= units || text[i] < 0xdc00 || text[i] > 0xdfff)
                return finish(r, XBOT_WM_ARGUMENT, 0, 0);
        } else if (c >= 0xdc00 && c <= 0xdfff) return finish(r, XBOT_WM_ARGUMENT, 0, 0);
    }
    for (i = 0; i < units; ++i) {
        s = post(d, WM_CHAR, (WPARAM)text[i], (LPARAM)1, i, r);
        if (s != XBOT_WM_OK) return s;
    }
    return finish(r, XBOT_WM_OK, 0, units);
}
