#ifndef XBOT_ADB_H
#define XBOT_ADB_H

/* Build against XRT with XRT_MODULE_PROCESS_RUN enabled. No global device
 * state or implicit connect/disconnect. Strings are UTF-8, borrowed per call. */
#include <stdint.h>
#include <xrt.h>
#ifndef XRT_FEATURE_PROCESS_RUN
#error "xbot_adb requires XRT_MODULE_PROCESS_RUN"
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef enum xbot_adb_status {
    XBOT_ADB_OK = 0,
    XBOT_ADB_ARGUMENT,
    XBOT_ADB_PROCESS_ERROR,
    XBOT_ADB_TIMEOUT,
    XBOT_ADB_EXIT_ERROR,
    XBOT_ADB_BAD_IMAGE,
    XBOT_ADB_IME_MISMATCH /* current default IME does not exactly match */
} xbot_adb_status;

typedef struct xbot_adb_device {
    const char *adb_path; /* executable, not a shell command */
    const char *serial;   /* required; passed as one -s argument */
    int64_t timeout_ms;   /* strictly positive */
} xbot_adb_device;

typedef struct xbot_adb_result {
    xbot_adb_status status;
    xprocessresult process; /* stdout/stderr are byte arrays, not C strings */
} xbot_adb_result;

/* Each call writes a fresh result: release a previous result first. Always
 * release even after failure. stdout/stderr live until result_unit().
 * Screenshot stdout is PNG bytes, limited to 16 MiB; stderr to 1 MiB.
 * Only the PNG signature is checked, not the complete image or CRC.
 * Text accepts only ASCII letters, digits, space, '_', '-', '.' and ',';
 * spaces become Android input's %s; at most 4096 input bytes per call.
 * xbot_adb_text is the legacy ASCII path. For Unicode use the explicitly
 * selected ADBKeyboard-compatible IME with xbot_adb_text_utf8 below.
 * Tap/swipe coordinates and key code must be nonnegative; duration > 0.
 * A non-OK action result other than ARGUMENT is uncertain: the device may
 * already have executed the action, including after timeout or nonzero exit.
 * No call retries. OK means adb exited zero, not that UI effect was verified.
 * Timeout covers XRT process run and pipe draining; stop cleanup may take longer.
 */
void xbot_adb_result_unit(xbot_adb_result *result);
xbot_adb_status xbot_adb_screenshot(const xbot_adb_device *device, xbot_adb_result *result);
xbot_adb_status xbot_adb_tap(const xbot_adb_device *device, int x, int y, xbot_adb_result *result);
xbot_adb_status xbot_adb_swipe(const xbot_adb_device *device, int x1, int y1, int x2, int y2, int duration_ms, xbot_adb_result *result);
xbot_adb_status xbot_adb_key(const xbot_adb_device *device, int keycode, xbot_adb_result *result);
xbot_adb_status xbot_adb_text(const xbot_adb_device *device, const char *text, xbot_adb_result *result);

/* Send valid, nonempty, NUL-terminated UTF-8 (up to 4096 bytes) via an
 * already installed, enabled and selected ADBKeyboard-compatible IME.
 * ime is the exact current Android component, e.g.
 * "com.android.adbkeyboard/.AdbIME". Its package receives the Base64
 * ADB_INPUT_B64 broadcast. No installation, enable or switch is performed.
 * The current default is queried on every call and must match exactly; a
 * mismatch returns XBOT_ADB_IME_MISMATCH without sending input (surrounding
 * ASCII whitespace in the settings output is ignored). Each of the two adb
 * invocations has its own timeout. Android may
 * switch IMEs between the check and broadcast; successful adb exit does not
 * prove a receiver or focused editor committed the text. Embedded NUL cannot
 * be represented. The compatible IME and editor determine actual Unicode
 * support; this path is not a guarantee of full Unicode delivery. No
 * normalization, chunking or retries are performed.
 * On query failure/mismatch result contains the query process output; otherwise
 * it contains the broadcast result. Release the result as usual. */
xbot_adb_status xbot_adb_text_utf8(const xbot_adb_device *device, const char *ime,
                                    const char *text, xbot_adb_result *result);

#ifdef __cplusplus
}
#endif
#endif
