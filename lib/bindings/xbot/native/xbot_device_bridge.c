#include "xbot_device_bridge.h"
#include "xbot_win.h"
#include "xbot_adb.h"
#include "xbot_win_find.h"
#include "xbot_win_message.h"
#include "xbot_win_print.h"
#include "xbot_win_dxgi.h"
#include <limits.h>
#include <string.h>
#ifndef XRT_FEATURE_ATOMIC
#error "xbot_device_bridge requires XRT_MODULE_ATOMIC"
#endif

struct XbotDevice {
    int kind; /* 1 Windows, 2 Android, 3 DXGI output */
    xatomic32 busy;
    xbot_win_device win;
    xbot_wm_device wm;
    xbot_win_print_device print;
    xbot_adb_device adb;
    xbot_dxgi *dxgi;
    char *path, *serial;
};

void xbotDeviceFree(XbotDevice *d)
{
    if (!d) return;
    if (d->kind == 1) { xbot_win_close(&d->win); xbot_wm_close(&d->wm); xbot_win_print_close(&d->print); }
    if (d->kind == 3) xbot_dxgi_close(d->dxgi);
    xrtFree(d->path); xrtFree(d->serial); xrtFree(d);
}
static bool destroy_device(void *p) { xbotDeviceFree((XbotDevice *)p); return true; }
const XL6_ForeignViewDescriptorV1 xbotDevicePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xbot.device", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy_device, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
static XbotDevice *allocate_device(void)
{
    XbotDevice *d = (XbotDevice *)xrtCalloc(1, sizeof(*d));
    if (d) xrtAtomic32Init(&d->busy, 0);
    return d;
}
static int enter(XbotDevice *d, int kind)
{
    return d && d->kind == kind && xrtAtomic32Exchange(&d->busy, 1, XMEMORY_ACQUIRE) == 0;
}
static void leave(XbotDevice *d) { xrtAtomic32Store(&d->busy, 0, XMEMORY_RELEASE); }

int xbotDeviceDesktop(XbotDevice **out)
{
    XbotDevice *d; int s;
    if (!out) return -1;
    *out = NULL;
    d = allocate_device(); if (!d) return -1;
    s = xbot_win_open_desktop(&d->win, NULL);
    if (s) { xbotDeviceFree(d); return s; }
    d->kind = 1; *out = d; return 0;
}
int xbotDeviceWindow(uint64_t hwnd, XbotDevice **out)
{
    XbotDevice *d; int s;
    if (!out) return -1;
    *out = NULL;
    if (!hwnd || hwnd > (uint64_t)UINTPTR_MAX) return -1;
    d = allocate_device(); if (!d) return -1;
    d->kind = 1;
    s = xbot_win_open_window(&d->win, (HWND)(uintptr_t)hwnd, NULL);
    if (!s) s = xbot_wm_open(&d->wm, (HWND)(uintptr_t)hwnd, NULL);
    if (!s) s = xbot_win_print_open(&d->print, (HWND)(uintptr_t)hwnd, NULL);
    if (s) { xbotDeviceFree(d); return s; }
    *out = d; return 0;
}
int xbotDeviceAndroid(const char *adb, const char *serial, int64_t timeout, XbotDevice **out)
{
    XbotDevice *d;
    if (!out) return -1;
    *out = NULL;
    if (!adb || !*adb || !serial || !*serial || timeout <= 0) return -1;
    d = allocate_device(); if (!d) return -1;
    d->path = (char *)xrtMemDup(adb, strlen(adb) + 1);
    d->serial = (char *)xrtMemDup(serial, strlen(serial) + 1);
    if (!d->path || !d->serial) { xbotDeviceFree(d); return -1; }
    d->adb.adb_path = d->path; d->adb.serial = d->serial; d->adb.timeout_ms = timeout;
    d->kind = 2; *out = d; return 0;
}
int xbotDeviceBounds(XbotDevice *d, XbotBounds *out)
{
    RECT r; int s; int64_t w, h;
    if (!out) return -1;
    memset(out, 0, sizeof(*out));
    if (!enter(d, 1)) return -1;
    s = xbot_win_bounds(&d->win, &r, NULL);
    if (!s) {
        w = (int64_t)r.right - r.left; h = (int64_t)r.bottom - r.top;
        if (w <= 0 || h <= 0 || w > INT32_MAX || h > INT32_MAX) s = -1;
        else { out->left = r.left; out->top = r.top; out->width = (int32_t)w; out->height = (int32_t)h; }
    }
    leave(d); return s;
}
int xbotDeviceCaptureRgba(XbotDevice *d, int x, int y, int w, int h, void **out, size_t *size)
{
    size_t n; unsigned char *rgba; RECT r; int s;
    if (!out || !size) return -1;
    *out = NULL; *size = 0;
    if (w <= 0 || h <= 0 || (int64_t)x + w > INT32_MAX || (int64_t)y + h > INT32_MAX ||
        (size_t)w > SIZE_MAX / (size_t)h || (size_t)w * (size_t)h > SIZE_MAX / 4) return -1;
    n = (size_t)w * (size_t)h;
    /* Bound allocations independently of screen or untrusted dimensions. */
    if (n > 16777216u || !enter(d, 1)) return -1;
    rgba = (unsigned char *)xrtMalloc(n * 4);
    if (!rgba) { leave(d); return -1; }
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    s = xbot_win_capture(&d->win, r, XBOT_WIN_RGBA, rgba, n * 4, (size_t)w * 4, NULL);
    if (!s) { *out = rgba; *size = n * 4; }
    else xrtFree(rgba);
    leave(d); return s;
}
int xbotDeviceScreenshotPng(XbotDevice *d, void **out, size_t *size)
{
    xbot_adb_result r; int s;
    if (!out || !size) return -1;
    *out = NULL; *size = 0;
    if (!enter(d, 2)) return -1;
    s = xbot_adb_screenshot(&d->adb, &r);
    if (!s) {
        *size = r.process.StdoutSize;
        *out = xrtMemDup(r.process.Stdout, *size);
        if (!*out) { *size = 0; s = -1; }
    }
    xbot_adb_result_unit(&r); leave(d); return s;
}
#define ADB_ACTION(call) do { xbot_adb_result r; int s; if (!enter(d, 2)) return -1; s = (call); xbot_adb_result_unit(&r); leave(d); return s; } while (0)
int xbotDeviceTap(XbotDevice *d, int x, int y) { ADB_ACTION(xbot_adb_tap(&d->adb, x, y, &r)); }
int xbotDeviceSwipe(XbotDevice *d, int x1, int y1, int x2, int y2, int ms) { ADB_ACTION(xbot_adb_swipe(&d->adb, x1, y1, x2, y2, ms, &r)); }
int xbotDeviceKey(XbotDevice *d, int key) { ADB_ACTION(xbot_adb_key(&d->adb, key, &r)); }
int xbotDeviceText(XbotDevice *d, const char *text) { ADB_ACTION(xbot_adb_text(&d->adb, text, &r)); }
int xbotDeviceTextUtf8(XbotDevice *d, const char *ime, const char *text) { ADB_ACTION(xbot_adb_text_utf8(&d->adb, ime, text, &r)); }

int xbotDeviceWindowState(XbotDevice *d)
{
    DWORD pid = 0, tid; int state;
    if (!enter(d, 1)) return -1;
    if (!d->win.hwnd) { leave(d); return -1; }
    tid = IsWindow(d->win.hwnd) ? GetWindowThreadProcessId(d->win.hwnd, &pid) : 0;
    if (!tid || tid != d->win.thread_id || pid != d->win.process_id) { leave(d); return -3; }
    state = (IsWindowVisible(d->win.hwnd) ? 1 : 0) |
            (IsIconic(d->win.hwnd) ? 2 : 0) |
            (GetForegroundWindow() == d->win.hwnd ? 4 : 0);
    leave(d); return state;
}
/* Used by Snapshot to choose a backend. This is not a retained pointer. */
int xbotDeviceKind(XbotDevice *d)
{
    int kind;
    if (!d || xrtAtomic32Exchange(&d->busy, 1, XMEMORY_ACQUIRE) != 0) return -1;
    kind = d->kind; leave(d); return kind;
}
static uint32_t png_be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
int xbotDeviceClickUnified(XbotDevice *d, int x, int y, int mode)
{
    int s; xbot_adb_result r; const unsigned char *p;
    if (!d || (mode != 0 && mode != 1)) return -1;
    if (d->kind == 2) {
        if (mode || x < 0 || y < 0 || !enter(d, 2)) return -1;
        /* Never send a tap if dimensions are unknown. IHDR is used only as a
         * bounds guard, not as proof the image is fully valid or current. */
        s = xbot_adb_screenshot(&d->adb, &r);
        if (!s) {
            p = (const unsigned char *)r.process.Stdout;
            if (r.process.StdoutSize < 33 || png_be32(p+8) != 13 ||
                memcmp(p+12, "IHDR", 4) || !png_be32(p+16) || !png_be32(p+20) ||
                png_be32(p+16) > INT32_MAX || png_be32(p+20) > INT32_MAX ||
                (uint32_t)x >= png_be32(p+16) || (uint32_t)y >= png_be32(p+20)) s = -1;
        }
        xbot_adb_result_unit(&r);
        if (!s) { s = xbot_adb_tap(&d->adb, x, y, &r); xbot_adb_result_unit(&r); }
        leave(d); return s;
    }
    if (!enter(d, 1)) return -1;
    if (d->win.hwnd && mode == 0) {
        s = xbot_wm_mouse(&d->wm, x, y, XBOT_WM_LEFT_DOWN, 0, NULL);
        if (!s && xbot_wm_mouse(&d->wm, x, y, XBOT_WM_LEFT_UP, 0, NULL)) s = -2;
    } else {
        s = xbot_win_mouse(&d->win, x, y, XBOT_WIN_LEFT_DOWN, 0, NULL);
        if (!s && xbot_win_mouse(&d->win, x, y, XBOT_WIN_LEFT_UP, 0, NULL)) s = -2;
    }
    leave(d); return s;
}
int xbotDeviceKeyUnified(XbotDevice *d, int key, int mode, int extended)
{
    int s; xbot_adb_result r;
    if (!d || (mode != 0 && mode != 1) || (extended != 0 && extended != 1)) return -1;
    if (d->kind == 2) {
        if (mode || extended || !enter(d, 2)) return -1;
        s = xbot_adb_key(&d->adb, key, &r); xbot_adb_result_unit(&r); leave(d); return s;
    }
    if (key <= 0 || key > 255 || !enter(d, 1)) return -1;
    if (d->win.hwnd && mode == 0) {
        /* Do not release a key already held by a previous explicit message call. */
        if (d->wm.keys[key]) { leave(d); return XBOT_WM_STATE; }
        s = xbot_wm_key(&d->wm, (unsigned)key, 1, extended, NULL);
        if (!s && xbot_wm_key(&d->wm, (unsigned)key, 0, extended, NULL)) s = -2;
    } else {
        s = xbot_win_key(&d->win, (unsigned)key, 1, extended, NULL);
        if (!s && xbot_win_key(&d->win, (unsigned)key, 0, extended, NULL)) s = -2;
    }
    leave(d); return s;
}
int xbotDeviceTextUnified(XbotDevice *d, const char *text, int mode)
{
    int s; uint16 *wide; size_t units = 0; xbot_adb_result r;
    if (!d || !text || !*text || (mode != 0 && mode != 1)) return -1;
    if (d->kind == 2) {
        if (mode || !enter(d, 2)) return -1;
        s = xbot_adb_text(&d->adb, text, &r); xbot_adb_result_unit(&r); leave(d); return s;
    }
    if (!enter(d, 1)) return -1;
    wide = xrtUtf8To16(text, &units);
    if (!wide) { leave(d); return -1; }
    if (units > 4096) s = -1;
    else if (d->win.hwnd && mode == 0) s = xbot_wm_text(&d->wm, wide, units, NULL);
    else s = xbot_win_text(&d->win, wide, units, NULL);
    xrtFree(wide); leave(d); return s;
}
int xbotDeviceMouse(XbotDevice *d, int x, int y, int action, int wheel)
{
    int s; if (!enter(d, 1)) return -1;
    s = xbot_win_mouse(&d->win, x, y, (xbot_win_mouse_action)action, wheel, NULL);
    leave(d); return s;
}
int xbotDeviceWinKey(XbotDevice *d, unsigned int key, int down, int extended)
{
    int s; if (!enter(d, 1)) return -1;
    s = xbot_win_key(&d->win, key, down, extended, NULL);
    leave(d); return s;
}

int xbotDeviceMessageMouse(XbotDevice *d, int x, int y, int action, int wheel)
{
    int s; if (!enter(d, 1)) return -1;
    s = xbot_wm_mouse(&d->wm, x, y, (xbot_wm_mouse_action)action, wheel, NULL);
    leave(d); return s;
}
int xbotDeviceMessageKey(XbotDevice *d, unsigned int key, int down, int extended)
{
    int s; if (!enter(d, 1)) return -1;
    s = xbot_wm_key(&d->wm, key, down, extended, NULL);
    leave(d); return s;
}
int xbotDeviceMessageText(XbotDevice *d, const char *utf8)
{
    uint16 *text; size_t units = 0; int s;
    if (!utf8) return -1;
    if (!enter(d, 1)) return -1;
    text = xrtUtf8To16(utf8, &units);
    if (!text) { leave(d); return -1; }
    s = xbot_wm_text(&d->wm, text, units, NULL);
    xrtFree(text); leave(d); return s;
}
int xbotDeviceCapturePrintRgba(XbotDevice *d, int x, int y, int w, int h, void **out, size_t *size)
{
    size_t n; unsigned char *rgba; RECT r; int s;
    if (!out || !size) return -1;
    *out = NULL; *size = 0;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || (int64_t)x+w > INT32_MAX ||
        (int64_t)y+h > INT32_MAX || (size_t)w > SIZE_MAX/(size_t)h ||
        (size_t)w*(size_t)h > SIZE_MAX/4) return -1;
    n = (size_t)w*(size_t)h;
    if (n > 16777216u || !enter(d, 1)) return -1;
    rgba = (unsigned char *)xrtMalloc(n*4);
    if (!rgba) { leave(d); return -1; }
    r.left = x; r.top = y; r.right = x+w; r.bottom = y+h;
    s = xbot_win_print_capture(&d->print, r, rgba, n*4, (size_t)w*4, NULL);
    if (!s) { *out = rgba; *size = n*4; } else xrtFree(rgba);
    leave(d); return s;
}
int xbotFindWindow(const char *title, const char *class_name, uint32_t pid, uint64_t *hwnd)
{
    xbot_win_find_query q; xbot_win_find_result result; size_t count=0, total=0;
    int status;
    if (!title || !class_name || !hwnd) return XBOT_WIN_FIND_ARGUMENT;
    *hwnd = 0;
    q.title_utf8 = *title ? title : NULL; q.class_utf8 = *class_name ? class_name : NULL; q.process_id = pid;
    status = xbot_win_find(&q, &result, 1, &count, &total, NULL);
    if (status == XBOT_WIN_FIND_OK && count) *hwnd = xbot_win_find_hwnd_to_u64(result.hwnd);
    return status;
}

int xbotDeviceDxgi(uint32_t adapter, uint32_t output, XbotDevice **out)
{
    XbotDevice *d; int s;
    if (!out) return -1;
    *out = NULL; d = allocate_device(); if (!d) return -1;
    d->kind = 3;
    s = xbot_dxgi_open(adapter, output, &d->dxgi, NULL);
    if (s) { xbotDeviceFree(d); return s; }
    *out = d; return 0;
}
int xbotDeviceDxgiReset(XbotDevice *d)
{
    int s; if (!enter(d, 3)) return -1;
    s = xbot_dxgi_reset(d->dxgi, NULL); leave(d); return s;
}
int xbotDeviceDxgiBounds(XbotDevice *d, XbotBounds *out)
{
    RECT r; int s; int64_t w,h;
    if (!out) return -1;
    memset(out, 0, sizeof(*out)); if (!enter(d, 3)) return -1;
    s = xbot_dxgi_bounds(d->dxgi, &r, NULL);
    if (!s) {
        w = (int64_t)r.right-r.left; h = (int64_t)r.bottom-r.top;
        if (w<=0 || h<=0 || w>INT32_MAX || h>INT32_MAX) s=-1;
        else { out->left=r.left; out->top=r.top; out->width=(int32_t)w; out->height=(int32_t)h; }
    }
    leave(d); return s;
}
int xbotDeviceDxgiCapture(XbotDevice *d, int x, int y, int w, int h, uint32_t timeout, void **out, size_t *size)
{
    size_t n; unsigned char *rgba; RECT r; int s;
    if (!out || !size) return -1;
    *out=NULL; *size=0;
    if (w<=0 || h<=0 || timeout>1000 || (int64_t)x+w>INT32_MAX || (int64_t)y+h>INT32_MAX ||
        (size_t)w>SIZE_MAX/(size_t)h || (size_t)w*(size_t)h>SIZE_MAX/4) return -1;
    n=(size_t)w*(size_t)h;
    if (n>16777216u || !enter(d,3)) return -1;
    rgba=(unsigned char *)xrtMalloc(n*4); if (!rgba) { leave(d); return -1; }
    r.left=x; r.top=y; r.right=x+w; r.bottom=y+h;
    s=xbot_dxgi_capture(d->dxgi,r,timeout,rgba,n*4,(size_t)w*4,NULL);
    if (!s) { *out=rgba; *size=n*4; } else xrtFree(rgba);
    leave(d); return s;
}
