#include "../include/xbot_win_print.h"
#include <stdint.h>
#include <string.h>

#define PRINT_MAX_DIM 16384
#define PRINT_MAX_BYTES ((size_t)256 * 1024 * 1024)
#ifndef XBOT_PRINT_WINDOW_CALL
static BOOL xbot_call_print_window(HWND hwnd, HDC dc, UINT flags) {
    typedef BOOL (WINAPI *print_window_fn)(HWND, HDC, UINT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    print_window_fn fn = user32 ? (print_window_fn)(uintptr_t)GetProcAddress(user32, "PrintWindow") : NULL;
    if (!fn) { SetLastError(ERROR_PROC_NOT_FOUND); return FALSE; }
    return fn(hwnd, dc, flags);
}
#define XBOT_PRINT_WINDOW_CALL xbot_call_print_window
#endif

static xbot_win_print_status print_result(xbot_win_print_error *err,
                                           xbot_win_print_status code, DWORD win32) {
    if (err) { err->code = code; err->win32 = win32; }
    return code;
}

void xbot_win_print_close(xbot_win_print_device *dev) {
    if (dev) memset(dev, 0, sizeof(*dev));
}

xbot_win_print_status xbot_win_print_open(xbot_win_print_device *dev, HWND hwnd,
                                          xbot_win_print_error *err) {
    DWORD pid = 0, tid;
    if (!dev || !hwnd) return print_result(err, XBOT_WIN_PRINT_ARGUMENT, 0);
    if (!IsWindow(hwnd) || !(tid = GetWindowThreadProcessId(hwnd, &pid)) || !pid)
        return print_result(err, XBOT_WIN_PRINT_WINDOW_GONE, 0);
    dev->hwnd = hwnd; dev->process_id = pid; dev->thread_id = tid;
    return print_result(err, XBOT_WIN_PRINT_OK, 0);
}

static xbot_win_print_status print_valid(const xbot_win_print_device *dev,
                                          xbot_win_print_error *err) {
    DWORD pid = 0, tid;
    if (!dev) return print_result(err, XBOT_WIN_PRINT_ARGUMENT, 0);
    if (!dev->hwnd || !dev->process_id || !dev->thread_id)
        return print_result(err, XBOT_WIN_PRINT_NOT_BOUND, 0);
    if (!IsWindow(dev->hwnd) || !(tid = GetWindowThreadProcessId(dev->hwnd, &pid)) ||
        tid != dev->thread_id || pid != dev->process_id)
        return print_result(err, XBOT_WIN_PRINT_WINDOW_GONE, 0);
    return XBOT_WIN_PRINT_OK;
}

xbot_win_print_status xbot_win_print_bounds(const xbot_win_print_device *dev,
                                            RECT *bounds, xbot_win_print_error *err) {
    RECT r;
    int64_t w, h;
    xbot_win_print_status st;
    if (!bounds) return print_result(err, XBOT_WIN_PRINT_ARGUMENT, 0);
    st = print_valid(dev, err); if (st != XBOT_WIN_PRINT_OK) return st;
    SetLastError(0);
    if (!GetClientRect(dev->hwnd, &r))
        return print_result(err, XBOT_WIN_PRINT_SYSTEM, GetLastError());
    w = (int64_t)r.right - r.left; h = (int64_t)r.bottom - r.top;
    if (r.left != 0 || r.top != 0 || w <= 0 || h <= 0 ||
        w > PRINT_MAX_DIM || h > PRINT_MAX_DIM ||
        (uint64_t)w * (uint64_t)h * 4 > PRINT_MAX_BYTES)
        return print_result(err, XBOT_WIN_PRINT_BOUNDS, 0);
    *bounds = r;
    return print_result(err, XBOT_WIN_PRINT_OK, 0);
}

xbot_win_print_status xbot_win_print_capture(const xbot_win_print_device *dev,
                                             RECT roi, void *pixels, size_t capacity,
                                             size_t stride, xbot_win_print_error *err) {
    RECT bounds, after;
    int64_t w64 = (int64_t)roi.right - roi.left, h64 = (int64_t)roi.bottom - roi.top;
    size_t w, h, row, needed, full_row, full_size, x, y;
    HDC mem = NULL;
    HBITMAP bitmap = NULL;
    HGDIOBJ old = NULL;
    void *bits = NULL;
    BITMAPINFO info;
    xbot_win_print_status st;
    DWORD error;
    if (!pixels) return print_result(err, XBOT_WIN_PRINT_ARGUMENT, 0);
    st = xbot_win_print_bounds(dev, &bounds, err); if (st != XBOT_WIN_PRINT_OK) return st;
    if (w64 <= 0 || h64 <= 0 || roi.left < 0 || roi.top < 0 ||
        roi.right > bounds.right || roi.bottom > bounds.bottom)
        return print_result(err, XBOT_WIN_PRINT_BOUNDS, 0);
    w = (size_t)w64; h = (size_t)h64; row = w * 4;
    if (stride < row || (h > 1 && stride > (SIZE_MAX - row) / (h - 1)))
        return print_result(err, XBOT_WIN_PRINT_BUFFER, 0);
    needed = (h - 1) * stride + row;
    if (capacity < needed || (uintptr_t)pixels > UINTPTR_MAX - needed)
        return print_result(err, XBOT_WIN_PRINT_BUFFER, 0);
    full_row = (size_t)bounds.right * 4;
    full_size = full_row * (size_t)bounds.bottom;
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = bounds.right; info.bmiHeader.biHeight = -bounds.bottom;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetLastError(0);
    mem = CreateCompatibleDC(NULL); if (!mem) goto failed;
    SetLastError(0);
    bitmap = CreateDIBSection(mem, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bitmap || !bits) goto failed;
    /* Initialize even if the target reports success without painting. */
    memset(bits, 0, full_size);
    SetLastError(0);
    old = SelectObject(mem, bitmap);
    if (!old || old == HGDI_ERROR) { old = NULL; goto failed; }
    SetLastError(0);
    if (!XBOT_PRINT_WINDOW_CALL(dev->hwnd, mem, PW_CLIENTONLY)) goto failed;
    SetLastError(0);
    if (!GdiFlush()) goto failed;
    st = xbot_win_print_bounds(dev, &after, err); if (st != XBOT_WIN_PRINT_OK) goto cleanup;
    if (after.left != bounds.left || after.top != bounds.top ||
        after.right != bounds.right || after.bottom != bounds.bottom) {
        st = print_result(err, XBOT_WIN_PRINT_BOUNDS, 0); goto cleanup;
    }
    for (y = 0; y < h; ++y) {
        const unsigned char *src = (const unsigned char *)bits +
            ((size_t)roi.top + y) * full_row + (size_t)roi.left * 4;
        unsigned char *dst = (unsigned char *)pixels + y * stride;
        for (x = 0; x < w; ++x) {
            dst[x * 4] = src[x * 4 + 2];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4];
            dst[x * 4 + 3] = 255;
        }
    }
    st = print_result(err, XBOT_WIN_PRINT_OK, 0); goto cleanup;
failed:
    error = GetLastError(); st = print_result(err, XBOT_WIN_PRINT_SYSTEM, error);
cleanup:
    if (old) SelectObject(mem, old);
    if (bitmap) DeleteObject(bitmap);
    if (mem) DeleteDC(mem);
    return st;
}
