#ifndef XBOT_WIN_FIND_H
#define XBOT_WIN_FIND_H

/* Standalone Windows API; link user32 and kernel32. */
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xbot_win_find_status {
    XBOT_WIN_FIND_OK = 0,
    XBOT_WIN_FIND_ARGUMENT,
    XBOT_WIN_FIND_UTF8,
    XBOT_WIN_FIND_LIMIT,
    XBOT_WIN_FIND_SYSTEM
} xbot_win_find_status;

typedef struct xbot_win_find_query {
    const char *title_utf8; /* NULL: any; otherwise exact, including empty */
    const char *class_utf8; /* NULL: any; otherwise exact */
    DWORD process_id;       /* 0: any */
} xbot_win_find_query;

typedef struct xbot_win_find_result {
    HWND hwnd;              /* borrowed; never destroy through this API */
    DWORD process_id;
    DWORD thread_id;
} xbot_win_find_result;

/* Enumerate top-level windows, including hidden/owned windows, on the calling
 * thread's current desktop; excludes child and message-only windows. Filters
 * are ANDed. Strings must be NUL-terminated, valid UTF-8; matching is exact,
 * case-sensitive UTF-16 code-unit equality, without normalization or locale
 * folding. No substring matching. Empty title is distinct from NULL. Each
 * converted filter is limited to 32766 UTF-16 units excluding NUL.
 *
 * Caller owns query and results; results may be NULL only if capacity is 0.
 * count and total are required. All input/output objects (including optional
 * win32_error and filter strings) must be disjoint, except that result array
 * elements are adjacent as usual. On success count is min(total, capacity), total counts all observed
 * matches, in unspecified EnumWindows order. Thus count < total signals
 * truncation. On failure both counts are zero and result contents are
 * unspecified. win32_error is optional; set to zero if no Win32 error is known.
 * Per-window lookup failures or disappearing windows are skipped. Titles of
 * 32767 UTF-16 units or more are skipped if a title filter is used; class
 * names follow the Win32 255-unit limit. An empty title and a title retrieval
 * failure with no Win32 error are indistinguishable.
 * Window text can change during enumeration, and GetWindowTextW on a window
 * belonging to this process can synchronously invoke its window procedure.
 *
 * Results are snapshots, not ownership or stable identities. A window may be
 * destroyed or an HWND reused immediately, including within the same PID/TID;
 * even IsWindow and PID/TID revalidation cannot prove identity. Callers must
 * synchronize lifetime with the owner when identity matters. */
xbot_win_find_status xbot_win_find(const xbot_win_find_query *query,
                                  xbot_win_find_result *results, size_t capacity,
                                  size_t *count, size_t *total, DWORD *win32_error);

/* Lossless HWND integer transport, not a validity or identity check. Conversion
 * from integer rejects zero and values not representable by uintptr_t; output
 * is unchanged on failure. Do not cast through long/int (truncates on Win64). */
uint64_t xbot_win_find_hwnd_to_u64(HWND hwnd);
int xbot_win_find_hwnd_from_u64(uint64_t value, HWND *hwnd);

#ifdef __cplusplus
}
#endif
#endif
