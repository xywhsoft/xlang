#include "../include/xbot_win.h"
#include <limits.h>
#include <string.h>

#define DEVICE_DESKTOP 1u
#define DEVICE_WINDOW 2u

static xbot_win_status result(xbot_win_error *err, xbot_win_status code,
                              DWORD system_error, size_t completed) {
    if (err) { err->code = code; err->win32 = system_error; err->completed = completed; }
    return code;
}

void xbot_win_close(xbot_win_device *dev) {
    if (dev) memset(dev, 0, sizeof(*dev));
}

xbot_win_status xbot_win_open_desktop(xbot_win_device *dev, xbot_win_error *err) {
    if (!dev) return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    xbot_win_close(dev);
    dev->kind = DEVICE_DESKTOP;
    return result(err, XBOT_WIN_OK, 0, 0);
}

xbot_win_status xbot_win_open_window(xbot_win_device *dev, HWND hwnd, xbot_win_error *err) {
    DWORD pid = 0, tid;
    if (!dev || !hwnd) return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    if (!IsWindow(hwnd) || !(tid = GetWindowThreadProcessId(hwnd, &pid)) || !pid)
        return result(err, XBOT_WIN_WINDOW_GONE, 0, 0);
    dev->hwnd = hwnd; dev->process_id = pid; dev->thread_id = tid;
    dev->kind = DEVICE_WINDOW;
    return result(err, XBOT_WIN_OK, 0, 0);
}

static xbot_win_status valid(const xbot_win_device *dev, xbot_win_error *err) {
    DWORD pid = 0, tid;
    if (!dev) return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    if (dev->kind == DEVICE_DESKTOP) return XBOT_WIN_OK;
    if (dev->kind != DEVICE_WINDOW) return result(err, XBOT_WIN_NOT_BOUND, 0, 0);
    if (!IsWindow(dev->hwnd) || !(tid = GetWindowThreadProcessId(dev->hwnd, &pid)) ||
        tid != dev->thread_id || pid != dev->process_id)
        return result(err, XBOT_WIN_WINDOW_GONE, 0, 0);
    return XBOT_WIN_OK;
}

xbot_win_status xbot_win_bounds(const xbot_win_device *dev, RECT *rect, xbot_win_error *err) {
    RECT r;
    int64_t right, bottom;
    xbot_win_status st;
    if (!rect) return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    st = valid(dev, err); if (st != XBOT_WIN_OK) return st;
    if (dev->kind == DEVICE_WINDOW) {
        SetLastError(0);
        if (!GetClientRect(dev->hwnd, &r)) return result(err, XBOT_WIN_SYSTEM, GetLastError(), 0);
    } else {
        r.left = GetSystemMetrics(SM_XVIRTUALSCREEN); r.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
        right = (int64_t)r.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
        bottom = (int64_t)r.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (right > LONG_MAX || bottom > LONG_MAX) return result(err, XBOT_WIN_BOUNDS, 0, 0);
        r.right = (LONG)right; r.bottom = (LONG)bottom;
    }
    if (r.right <= r.left || r.bottom <= r.top) return result(err, XBOT_WIN_BOUNDS, 0, 0);
    *rect = r;
    return result(err, XBOT_WIN_OK, 0, 0);
}

xbot_win_status xbot_win_capture(const xbot_win_device *dev, RECT roi,
                                xbot_win_format format, void *pixels,
                                size_t size, size_t stride, xbot_win_error *err) {
    RECT bounds;
    int64_t w64 = (int64_t)roi.right - roi.left, h64 = (int64_t)roi.bottom - roi.top;
    size_t w, h, row, needed, y, x;
    HDC source = NULL, mem = NULL;
    HBITMAP bitmap = NULL;
    HGDIOBJ old = NULL;
    void *bits = NULL;
    BITMAPINFO info;
    DWORD error = 0;
    xbot_win_status st;
    if (!pixels || (format != XBOT_WIN_BGRA && format != XBOT_WIN_RGBA))
        return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    st = xbot_win_bounds(dev, &bounds, err); if (st != XBOT_WIN_OK) return st;
    if (w64 <= 0 || h64 <= 0 || w64 > INT_MAX || h64 > INT_MAX ||
        roi.left < bounds.left || roi.top < bounds.top || roi.right > bounds.right || roi.bottom > bounds.bottom)
        return result(err, XBOT_WIN_BOUNDS, 0, 0);
    w = (size_t)w64; h = (size_t)h64;
    if (w > SIZE_MAX / 4) return result(err, XBOT_WIN_BUFFER, 0, 0);
    row = w * 4;
    if (h > SIZE_MAX / row) return result(err, XBOT_WIN_BUFFER, 0, 0);
    if (stride < row || (h > 1 && stride > (SIZE_MAX - row) / (h - 1)))
        return result(err, XBOT_WIN_BUFFER, 0, 0);
    needed = (h - 1) * stride + row;
    if (size < needed || (uintptr_t)pixels > UINTPTR_MAX - needed)
        return result(err, XBOT_WIN_BUFFER, 0, 0);
    memset(&info, 0, sizeof(info));
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = (LONG)w; info.bmiHeader.biHeight = -(LONG)h;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetLastError(0);
    source = GetDC(dev->kind == DEVICE_WINDOW ? dev->hwnd : NULL);
    if (!source) goto failed;
    mem = CreateCompatibleDC(source); if (!mem) goto failed;
    bitmap = CreateDIBSection(source, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!bitmap || !bits) goto failed;
    old = SelectObject(mem, bitmap); if (!old || old == HGDI_ERROR) { old = NULL; goto failed; }
    if (!BitBlt(mem, 0, 0, (int)w, (int)h, source, roi.left, roi.top, SRCCOPY | CAPTUREBLT)) goto failed;
    if (!GdiFlush()) goto failed;
    /* Revalidate before publishing, although HWND lifetime cannot be made atomic. */
    st = valid(dev, err); if (st != XBOT_WIN_OK) goto cleanup;
    for (y = 0; y < h; ++y) {
        const unsigned char *src = (const unsigned char *)bits + y * row;
        unsigned char *dst = (unsigned char *)pixels + y * stride;
        for (x = 0; x < w; ++x) {
            dst[4*x] = src[4*x + (format == XBOT_WIN_RGBA ? 2 : 0)];
            dst[4*x+1] = src[4*x+1];
            dst[4*x+2] = src[4*x + (format == XBOT_WIN_RGBA ? 0 : 2)];
            dst[4*x+3] = 255;
        }
    }
    st = result(err, XBOT_WIN_OK, 0, 0); goto cleanup;
failed:
    error = GetLastError(); st = result(err, XBOT_WIN_SYSTEM, error, 0);
cleanup:
    if (old) SelectObject(mem, old);
    if (bitmap) DeleteObject(bitmap);
    if (mem) DeleteDC(mem);
    if (source) ReleaseDC(dev->kind == DEVICE_WINDOW ? dev->hwnd : NULL, source);
    return st;
}

static xbot_win_status input_ready(const xbot_win_device *dev, xbot_win_error *err) {
    xbot_win_status st = valid(dev, err);
    if (st != XBOT_WIN_OK) return st;
    if (dev->kind == DEVICE_WINDOW && GetForegroundWindow() != dev->hwnd)
        return result(err, XBOT_WIN_NOT_FOREGROUND, 0, 0);
    return XBOT_WIN_OK;
}

xbot_win_status xbot_win_mouse(const xbot_win_device *dev, int x, int y,
                              xbot_win_mouse_action action, int wheel_delta, xbot_win_error *err) {
    RECT r; POINT p; INPUT in; DWORD flags = 0;
    xbot_win_status st;
    if (action < XBOT_WIN_MOVE || action > XBOT_WIN_WHEEL)
        return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    st = input_ready(dev, err); if (st != XBOT_WIN_OK) return st;
    st = xbot_win_bounds(dev, &r, err); if (st != XBOT_WIN_OK) return st;
    if (x < r.left || x >= r.right || y < r.top || y >= r.bottom)
        return result(err, XBOT_WIN_BOUNDS, 0, 0);
    p.x = x; p.y = y;
    if (dev->kind == DEVICE_WINDOW) {
        SetLastError(0);
        if (!ClientToScreen(dev->hwnd, &p)) return result(err, XBOT_WIN_SYSTEM, GetLastError(), 0);
    }
    st = input_ready(dev, err); if (st != XBOT_WIN_OK) return st;
    SetLastError(0);
    if (!SetCursorPos(p.x, p.y)) return result(err, XBOT_WIN_SYSTEM, GetLastError(), 0);
    if (action == XBOT_WIN_MOVE) return result(err, XBOT_WIN_OK, 0, 1);
    switch (action) {
        case XBOT_WIN_LEFT_DOWN: flags = MOUSEEVENTF_LEFTDOWN; break;
        case XBOT_WIN_LEFT_UP: flags = MOUSEEVENTF_LEFTUP; break;
        case XBOT_WIN_RIGHT_DOWN: flags = MOUSEEVENTF_RIGHTDOWN; break;
        case XBOT_WIN_RIGHT_UP: flags = MOUSEEVENTF_RIGHTUP; break;
        case XBOT_WIN_MIDDLE_DOWN: flags = MOUSEEVENTF_MIDDLEDOWN; break;
        case XBOT_WIN_MIDDLE_UP: flags = MOUSEEVENTF_MIDDLEUP; break;
        case XBOT_WIN_WHEEL: flags = MOUSEEVENTF_WHEEL; break;
        default: break;
    }
    st = input_ready(dev, err); if (st != XBOT_WIN_OK) return result(err, XBOT_WIN_PARTIAL, 0, 1);
    memset(&in, 0, sizeof(in)); in.type = INPUT_MOUSE; in.mi.dwFlags = flags;
    if (action == XBOT_WIN_WHEEL) in.mi.mouseData = (DWORD)wheel_delta;
    SetLastError(0);
    if (SendInput(1, &in, sizeof(in)) != 1) return result(err, XBOT_WIN_PARTIAL, GetLastError(), 1);
    return result(err, XBOT_WIN_OK, 0, 2);
}

xbot_win_status xbot_win_key(const xbot_win_device *dev, unsigned int vk,
                            int down, int extended, xbot_win_error *err) {
    INPUT in; xbot_win_status st;
    if (!vk || vk > 255 || (down != 0 && down != 1) || (extended != 0 && extended != 1))
        return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    st = input_ready(dev, err); if (st != XBOT_WIN_OK) return st;
    memset(&in, 0, sizeof(in)); in.type = INPUT_KEYBOARD; in.ki.wVk = (WORD)vk;
    in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    SetLastError(0);
    if (SendInput(1, &in, sizeof(in)) != 1) return result(err, XBOT_WIN_SYSTEM, GetLastError(), 0);
    return result(err, XBOT_WIN_OK, 0, 1);
}

xbot_win_status xbot_win_text(const xbot_win_device *dev, const uint16_t *text,
                             size_t length, xbot_win_error *err) {
    size_t i; xbot_win_status st;
    if ((!text && length) || length > SIZE_MAX / sizeof(*text) ||
        (length && (uintptr_t)text > UINTPTR_MAX - length * sizeof(*text)))
        return result(err, XBOT_WIN_ARGUMENT, 0, 0);
    for (i = 0; i < length; ++i) {
        unsigned int c = text[i];
        if (!c || (c >= 0xdc00 && c <= 0xdfff)) return result(err, XBOT_WIN_ARGUMENT, 0, 0);
        if (c >= 0xd800 && c <= 0xdbff) {
            if (i + 1 >= length || text[i+1] < 0xdc00 || text[i+1] > 0xdfff)
                return result(err, XBOT_WIN_ARGUMENT, 0, 0);
            ++i;
        }
    }
    st = input_ready(dev, err); if (st != XBOT_WIN_OK) return st;
    for (i = 0; i < length; ++i) {
        INPUT in[2]; UINT sent;
        st = input_ready(dev, err);
        if (st != XBOT_WIN_OK) return i ? result(err, XBOT_WIN_PARTIAL, 0, i) : st;
        memset(in, 0, sizeof(in)); in[0].type = in[1].type = INPUT_KEYBOARD;
        in[0].ki.wScan = in[1].ki.wScan = text[i];
        in[0].ki.dwFlags = KEYEVENTF_UNICODE;
        in[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        SetLastError(0); sent = SendInput(2, in, sizeof(INPUT));
        if (sent != 2) return result(err, (i || sent) ? XBOT_WIN_PARTIAL : XBOT_WIN_SYSTEM, GetLastError(), i);
    }
    return result(err, XBOT_WIN_OK, 0, length);
}
