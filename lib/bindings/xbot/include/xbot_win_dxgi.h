#ifndef XBOT_WIN_DXGI_H
#define XBOT_WIN_DXGI_H
#include <windows.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct xbot_dxgi xbot_dxgi;
typedef enum xbot_dxgi_status {
    XBOT_DXGI_OK = 0, XBOT_DXGI_ARGUMENT, XBOT_DXGI_BOUNDS,
    XBOT_DXGI_BUFFER, XBOT_DXGI_TIMEOUT, XBOT_DXGI_BUSY,
    XBOT_DXGI_ACCESS_LOST, XBOT_DXGI_UNSUPPORTED, XBOT_DXGI_SYSTEM,
    XBOT_DXGI_MEMORY
} xbot_dxgi_status;
typedef struct xbot_dxgi_error { xbot_dxgi_status code; long hresult; } xbot_dxgi_error;

/* Explicit zero-based DXGI factory adapter/output indices; no implicit primary
 * monitor or spanning. Indices may change after topology changes. The returned
 * object owns all its resources. Each object must be externally synchronized,
 * including close, and must not be used after close. No global capture state. */
xbot_dxgi_status xbot_dxgi_open(unsigned int adapter, unsigned int output,
                                xbot_dxgi **out, xbot_dxgi_error *err);
void xbot_dxgi_close(xbot_dxgi *capture);
/* Re-enumerates the same indices and recreates all DXGI objects. A topology
 * change may make the indices refer to a different output: verify bounds. On
 * failure the object remains closed and reset may be retried. */
xbot_dxgi_status xbot_dxgi_reset(xbot_dxgi *capture, xbot_dxgi_error *err);
/* Physical desktop coordinates from IDXGIOutput::GetDesc, half-open, possibly
 * negative. They are a snapshot; use a per-monitor-aware caller and reset on
 * display changes. Rotated outputs are currently rejected as unsupported. */
xbot_dxgi_status xbot_dxgi_bounds(xbot_dxgi *capture, RECT *bounds, xbot_dxgi_error *err);
/* ROI is in the selected output's physical desktop coordinates, no clipping.
 * timeout_ms is finite and <= 1000; it is shared by AcquireNextFrame and the
 * nonblocking GPU Map polling, starting immediately before acquisition or
 * pending readback; other driver calls, allocation, scheduling and conversion
 * are not bounded by it. BUSY preserves one not-yet-published GPU copy; retry
 * the identical ROI to finish it, even if the desktop is static. A different
 * ROI returns BUSY without acquiring or discarding it; reset cancels it. The
 * completed pending frame may be older than the retry call. Each copy is returned
 * at most once; TIMEOUT never returns an already published frame. Caller owns
 * pixels; top-down RGBA, alpha 255, stride >= width*4, padding untouched. Pixels
 * are untouched on every error/timeout. Size/range checks do not validate the
 * actual accessibility of caller memory. Protected content
 * may be masked. Cursor metadata is never composited; hardware/driver may have
 * already embedded the pointer in the desktop image, which cannot be removed.
 * ACCESS_LOST or any ReleaseFrame failure closes the session: caller must
 * reset and verify output again. */
xbot_dxgi_status xbot_dxgi_capture(xbot_dxgi *capture, RECT roi, unsigned int timeout_ms,
                                  void *pixels, size_t size, size_t stride, xbot_dxgi_error *err);
#ifdef __cplusplus
}
#endif
#endif
