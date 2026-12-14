#ifndef XBOT_WIN_H
#define XBOT_WIN_H

/* Windows-only, no OP/OpenCV dependency. Link user32 and gdi32. */
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xbot_win_status {
    XBOT_WIN_OK = 0, XBOT_WIN_ARGUMENT, XBOT_WIN_NOT_BOUND,
    XBOT_WIN_WINDOW_GONE, XBOT_WIN_BOUNDS, XBOT_WIN_BUFFER,
    XBOT_WIN_NOT_FOREGROUND, XBOT_WIN_SYSTEM, XBOT_WIN_PARTIAL
} xbot_win_status;

typedef struct xbot_win_error {
    xbot_win_status code;
    DWORD win32; /* Best-effort GetLastError; zero when unavailable. */
    size_t completed; /* Mouse: cursor move plus button events; key: events;
                       * text: complete UTF-16 units, never consumed count. */
} xbot_win_error;

typedef struct xbot_win_device {
    HWND hwnd; /* borrowed; never destroyed by this backend */
    DWORD process_id, thread_id;
    unsigned int kind;
} xbot_win_device;

typedef enum xbot_win_format { XBOT_WIN_BGRA = 1, XBOT_WIN_RGBA = 2 } xbot_win_format;
typedef enum xbot_win_mouse_action {
    XBOT_WIN_MOVE = 0, XBOT_WIN_LEFT_DOWN, XBOT_WIN_LEFT_UP,
    XBOT_WIN_RIGHT_DOWN, XBOT_WIN_RIGHT_UP, XBOT_WIN_MIDDLE_DOWN,
    XBOT_WIN_MIDDLE_UP, XBOT_WIN_WHEEL
} xbot_win_mouse_action;

/* Initialize/rebind caller-owned storage; no heap allocation. Close clears it;
 * never close/destroy the borrowed HWND. External synchronization is required.
 * Window binding stores PID/TID and revalidates on each call. Windows may reuse
 * an HWND in the same process/thread, so the caller must close on destruction
 * and must not assume this check proves object identity across reuse. */
xbot_win_status xbot_win_open_desktop(xbot_win_device *dev, xbot_win_error *err);
xbot_win_status xbot_win_open_window(xbot_win_device *dev, HWND hwnd, xbot_win_error *err);
void xbot_win_close(xbot_win_device *dev);

/* Rect is the current full virtual desktop (possibly negative origin), or the
 * window client area (0,0). Coordinates are those of the calling thread's DPI
 * awareness context; use a consistent per-monitor-aware context for physical
 * pixels. This API never changes process/thread DPI awareness. Operations on
 * different awareness contexts, monitor rearrangement, window resize/move or
 * destruction can invalidate earlier coordinates. */
xbot_win_status xbot_win_bounds(const xbot_win_device *dev, RECT *rect, xbot_win_error *err);

/* ROI is half-open, in bounds coordinates, no clipping. Buffer is top-down,
 * 4 bytes/pixel BGRA or RGBA, alpha always 255. stride >= width*4; size must
 * cover (height-1)*stride+width*4. Padding is untouched. On failure pixels are
 * untouched. GDI BitBlt captures the desktop or client DC; compositor, layered,
 * protected, minimized, occluded, GPU-rendered and remote-session content may
 * be blank/stale/obscured even on success. No PrintWindow, DXGI, hooks or
 * injection, no cursor capture, no off-screen/background capture guarantee. */
xbot_win_status xbot_win_capture(const xbot_win_device *dev, RECT roi,
                                xbot_win_format format, void *pixels,
                                size_t size, size_t stride, xbot_win_error *err);

/* Foreground SendInput only: window targets must themselves be foreground;
 * desktop targets affect whichever window has focus. Coordinates follow bounds.
 * Mouse action first moves to x,y then sends the requested button/wheel event;
 * wheel_delta is signed WHEEL_DELTA units and ignored for other actions.
 * Button/key down and up are separate calls; caller balances them even on error.
 * Input is asynchronous and subject to UIPI, focus races, desktop/session and
 * target application restrictions; success means submitted, not processed.
 * Mouse partial after the cursor moves reports completed=1, even when the
 * button event fails. No PostMessage/background, driver, hook, touch or
 * hardware input modes. */
xbot_win_status xbot_win_mouse(const xbot_win_device *dev, int x, int y,
                              xbot_win_mouse_action action, int wheel_delta,
                              xbot_win_error *err);
/* vk 1..255; extended marks an extended key; down is 0 or 1. */
xbot_win_status xbot_win_key(const xbot_win_device *dev, unsigned int vk,
                            int down, int extended, xbot_win_error *err);
/* Counted UTF-16, no NUL, strictly paired surrogates; submitted as Unicode
 * key down/up pairs. IME/target support varies. A partial result may leave a
 * key pressed or a partial surrogate pair sent; completed counts whole units. */
xbot_win_status xbot_win_text(const xbot_win_device *dev, const uint16_t *text,
                             size_t length, xbot_win_error *err);
#ifdef __cplusplus
}
#endif
#endif
