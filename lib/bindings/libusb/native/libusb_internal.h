#ifndef XLANG_LIBUSB_INTERNAL_H
#define XLANG_LIBUSB_INTERNAL_H

#include <libusb.h>
#include <stdatomic.h>

#ifdef _WIN32
#define XL_USB_API __declspec(dllexport)
#else
#define XL_USB_API __attribute__((visibility("default")))
#endif

struct XlUsbHotplug;
struct XlUsbDeviceRef;

typedef struct {
    libusb_context *native;
    atomic_uint refs;
    _Atomic(struct XlUsbHotplug *) retired_hotplug;
    int status;
} Usb;

typedef struct {
    Usb *owner;
    libusb_device_handle *native;
    atomic_uint refs;
    int status;
} Device;

void xl_usb_retain_context(Usb *context);
struct XlUsbDeviceRef *xl_usb_retain_device(Usb *context, libusb_device *native);
extern _Thread_local unsigned xl_usb_callback_depth;
void xl_usb_hotplug_reap(Usb *context);
void xl_usb_hotplug_dispose(Usb *context);
XL_USB_API void xl_usb_dispose(Usb *context);
XL_USB_API void xl_usb_device_close(Device *device);

#endif
