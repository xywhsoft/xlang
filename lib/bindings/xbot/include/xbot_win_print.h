#ifndef XBOT_WIN_PRINT_H
#define XBOT_WIN_PRINT_H

/* Independent Windows PrintWindow backend. Link user32 and gdi32. */
#include <windows.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xbot_win_print_status {
    XBOT_WIN_PRINT_OK = 0,
    XBOT_WIN_PRINT_ARGUMENT,
    XBOT_WIN_PRINT_NOT_BOUND,
    XBOT_WIN_PRINT_WINDOW_GONE,
    XBOT_WIN_PRINT_BOUNDS,
    XBOT_WIN_PRINT_BUFFER,
    XBOT_WIN_PRINT_SYSTEM
} xbot_win_print_status;

typedef struct xbot_win_print_error {
    xbot_win_print_status code;
    DWORD win32; /* Best effort only; many GDI/PrintWindow failures set no error. */
} xbot_win_print_error;

typedef struct xbot_win_print_device {
    HWND hwnd; /* borrowed: never destroyed or closed by this backend */
    DWORD process_id, thread_id;
} xbot_win_print_device;

/* Caller owns storage and must externally synchronize open, close, bounds and
 * capture, including HWND lifetime. A failed open leaves the binding unchanged.
 * PID/TID revalidation cannot detect HWND reuse by the same process/thread;
 * close on window destruction. A resize/destruction can race any validation. */
xbot_win_print_status xbot_win_print_open(xbot_win_print_device *dev, HWND hwnd,
                                          xbot_win_print_error *err);
void xbot_win_print_close(xbot_win_print_device *dev);
xbot_win_print_status xbot_win_print_bounds(const xbot_win_print_device *dev,
                                            RECT *bounds, xbot_win_print_error *err);

/* Half-open ROI in current client coordinates; no clipping. Top-down RGBA8,
 * alpha 255, stride >= ROI width*4, capacity >= (height-1)*stride+width*4.
 * Padding and all output pixels on failure remain untouched. Output storage,
 * device and error must not overlap. Caller owns the output; there is no backend
 * heap allocation. A temporary system DIB for the FULL client is limited to
 * 16384 pixels per dimension and 256 MiB. Oversize clients return BOUNDS.
 * Coordinates depend on the calling thread's DPI awareness; keep it consistent.
 *
 * Synchronous PrintWindow(PW_CLIENTONLY) can block indefinitely in the target;
 * there is no timeout/cancellation. Do not call on a latency-critical thread;
 * caller must manage worker lifetime and synchronization, including on timeout.
 * Success means only that Windows reported success and geometry still matched;
 * it does NOT prove nonblank, fresh, accurate, or complete pixels. Minimized,
 * occluded, GPU, protected, layered and uncooperative windows may fail or yield
 * blank/stale output. No cursor or capture guarantees. */
xbot_win_print_status xbot_win_print_capture(const xbot_win_print_device *dev,
                                             RECT roi, void *pixels, size_t capacity,
                                             size_t stride, xbot_win_print_error *err);

#ifdef __cplusplus
}
#endif
#endif
