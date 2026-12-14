#ifndef XBOT_DEVICE_BRIDGE_H
#define XBOT_DEVICE_BRIDGE_H

#include <stdint.h>
#include <stddef.h>
#include <__xl_runtime/xl6_foreign_view.h>

/* All handles are owned by the xlang foreign-view policy. No backend pointer
 * or borrowed HWND escapes. Calls on the same device must not overlap. */
typedef struct XbotDevice XbotDevice;
typedef struct XbotBounds { int32_t left, top, width, height; } XbotBounds;
extern const XL6_ForeignViewDescriptorV1 xbotDevicePolicy;
void xbotDeviceFree(XbotDevice *device);
int xbotDeviceDesktop(XbotDevice **out);
int xbotDeviceWindow(uint64_t hwnd, XbotDevice **out);
int xbotDeviceAndroid(const char *adb, const char *serial, int64_t timeout, XbotDevice **out);
int xbotDeviceDxgi(uint32_t adapter, uint32_t output, XbotDevice **out);
int xbotDeviceDxgiReset(XbotDevice *device);
int xbotDeviceDxgiBounds(XbotDevice *device, XbotBounds *out);
int xbotDeviceDxgiCapture(XbotDevice *device, int x, int y, int width, int height, uint32_t timeout, void **out, size_t *size);
int xbotDeviceBounds(XbotDevice *device, XbotBounds *out);
/* Results are independent allocations from the resident XRT. Capture of the
 * requested bounds-space ROI is top-down tightly packed RGBA (4 bytes/pixel).
 * PNG only has the backend's signature check, not full decoding/validation. */
int xbotDeviceCaptureRgba(XbotDevice *device, int x, int y, int width, int height, void **out, size_t *size);
int xbotDeviceScreenshotPng(XbotDevice *device, void **out, size_t *size);
/* Nonzero status is a backend error (or -1 for bridge/state/allocation).
 * Input may have taken effect even on failure: never automatically retry. */
int xbotDeviceTap(XbotDevice *device, int x, int y);
int xbotDeviceSwipe(XbotDevice *device, int x1, int y1, int x2, int y2, int ms);
int xbotDeviceKey(XbotDevice *device, int key);
int xbotDeviceText(XbotDevice *device, const char *text);
int xbotDeviceTextUtf8(XbotDevice *device, const char *ime, const char *text);
/* Unified operations: mode 0 = window messages / desktop foreground / ADB;
 * mode 1 = Windows foreground only. Key is a platform-native code (Windows VK
 * or Android keycode), not a cross-platform mapping. A click/key comprises two
 * ordered Windows events; -2 means the first succeeded and the second failed.
 * Any nonzero input result can be uncertain. Never retry or synthesize cleanup.
 * Android click checks the current PNG IHDR bounds first; rotation can race it.
 * Window coordinates are client-local; desktop coordinates use virtual bounds.
 * HWND identity and foreground checks cannot eliminate destruction/focus races.
 * Success means submission, not target handling. Callers must serialize Close. */
/* WindowState: -1 wrong kind/busy, -3 destroyed or PID/TID mismatch;
 * otherwise bit 0 visible, bit 1 minimized, bit 2 foreground. A momentary
 * observation only; HWND reuse in same PID/TID and subsequent races remain. */
int xbotDeviceWindowState(XbotDevice *device);
int xbotDeviceKind(XbotDevice *device);
int xbotDeviceClickUnified(XbotDevice *device, int x, int y, int mode);
int xbotDeviceKeyUnified(XbotDevice *device, int key, int mode, int extended);
int xbotDeviceTextUnified(XbotDevice *device, const char *text, int mode);
int xbotDeviceMouse(XbotDevice *device, int x, int y, int action, int wheel);
int xbotDeviceWinKey(XbotDevice *device, unsigned int key, int down, int extended);
/* Status domains are XBOT_WM_* and XBOT_WIN_PRINT_*, respectively. */
int xbotDeviceMessageMouse(XbotDevice *device, int x, int y, int action, int wheel);
int xbotDeviceMessageKey(XbotDevice *device, unsigned int key, int down, int extended);
int xbotDeviceMessageText(XbotDevice *device, const char *utf8);
int xbotDeviceCapturePrintRgba(XbotDevice *device, int x, int y, int width, int height, void **out, size_t *size);
/* Empty title/class means unfiltered; PID=0 means unfiltered. Returns first HWND
   in unspecified enumeration order; 0 means no match or an error (inspect status). */
int xbotFindWindow(const char *title, const char *class_name, uint32_t pid, uint64_t *hwnd);
#endif
