#ifndef XBOT_WIN_MESSAGE_H
#define XBOT_WIN_MESSAGE_H

/* Independent asynchronous Windows message input. Link user32. No hooks,
 * focus/activation changes, cursor movement, SendInput, or physical input.
 * Not a security boundary; use only with a target you are authorized to use. */
#include <windows.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xbot_wm_status {
    XBOT_WM_OK = 0, XBOT_WM_ARGUMENT, XBOT_WM_NOT_BOUND,
    XBOT_WM_WINDOW_GONE, XBOT_WM_BOUNDS, XBOT_WM_STATE,
    XBOT_WM_SYSTEM, XBOT_WM_PARTIAL
} xbot_wm_status;

typedef struct xbot_wm_result {
    xbot_wm_status status;
    DWORD win32;       /* best-effort error, zero if not applicable */
    size_t delivered;  /* successfully posted messages, NOT processed messages */
} xbot_wm_result;

typedef struct xbot_wm_device {
    HWND hwnd;                /* borrowed; never destroyed */
    DWORD process_id, thread_id;
    unsigned char keys[256], extended[256];
    unsigned int buttons;
} xbot_wm_device;

typedef enum xbot_wm_mouse_action {
    XBOT_WM_MOVE = 0, XBOT_WM_LEFT_DOWN, XBOT_WM_LEFT_UP,
    XBOT_WM_RIGHT_DOWN, XBOT_WM_RIGHT_UP, XBOT_WM_MIDDLE_DOWN,
    XBOT_WM_MIDDLE_UP, XBOT_WM_WHEEL
} xbot_wm_mouse_action;

/* Caller owns storage and serializes access; initialize to zero before first
 * open. Open preserves the old binding on failure; close clears local state
 * only (it does not synthesize releases). Revalidate PID/TID per operation;
 * HWND reuse on the same thread and destruction races cannot be ruled out. */
xbot_wm_status xbot_wm_open(xbot_wm_device *dev, HWND hwnd, xbot_wm_result *result);
void xbot_wm_close(xbot_wm_device *dev);

/* x,y are nonnegative client coordinates within the current client rectangle.
 * Wheel delta must be a nonzero signed 16-bit value; other actions require 0.
 * WM_MOUSEWHEEL receives screen coordinates; all packed coordinates must fit
 * signed 16-bit. Mouse wParam reflects this device's posted button and Ctrl/
 * Shift state, after the transition; it never reads real user input state.
 * Duplicate down/unmatched up are errors. No capture or hit-testing. */
xbot_wm_status xbot_wm_mouse(xbot_wm_device *dev, int x, int y,
                             xbot_wm_mouse_action action, int delta,
                             xbot_wm_result *result);

/* One message per call, repeat count 1. Repeated downs set previous-state;
 * ups require a prior down and use matching extended flag. Scan code uses the
 * target thread's keyboard layout; caller supplies the correct extended flag.
 * Alt and F10/system-key combinations are deliberately unsupported, as are
 * VK_PACKET and unmappable virtual keys.
 * This synthetic state does not modify GetKeyState/the target keyboard state.
 * Do not mix generic and left/right forms of Shift or Control in one session. */
xbot_wm_status xbot_wm_key(xbot_wm_device *dev, unsigned int vk, int down,
                           int extended, xbot_wm_result *result);

/* Unicode window targets only. Validated UTF-16, including surrogate pairs,
 * posted as ordered WM_CHAR units. Maximum 4096 units per call; validation precedes posting. A partial result may
 * stop between surrogate units. WM_CHAR is not IME/composition or key input. */
xbot_wm_status xbot_wm_text(xbot_wm_device *dev, const uint16_t *text,
                            size_t units, xbot_wm_result *result);

/* OK means queued by PostMessage, not processed, accepted semantically, or
 * acted upon. Queue quota, UIPI/integrity and target policy can reject posting;
 * applications may ignore synthetic messages. No processing acknowledgment,
 * retries, wait, or timeout is provided. All APIs return promptly except for
 * normal OS calls; the text loop is bounded. Coordinates use caller DPI context.
 * Target lifetime, message processing and synchronization are caller's duty. */
#ifdef __cplusplus
}
#endif
#endif
