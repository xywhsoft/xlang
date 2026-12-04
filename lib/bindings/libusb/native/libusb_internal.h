#ifndef XLANG_LIBUSB_INTERNAL_H
#define XLANG_LIBUSB_INTERNAL_H

#include <libusb.h>
#include <stdbool.h>
#include <stdatomic.h>

#ifndef _WIN32
#include <pthread.h>
#endif

#ifdef _WIN32
#define XL_USB_API __declspec(dllexport)
#else
#define XL_USB_API __attribute__((visibility("default")))
#endif

struct XlUsbHotplug;
struct XlUsbDeviceRef;
struct XlUsbPollNotifiers;
struct XlUsbLogListener;

typedef struct Usb {
    libusb_context *native;
    libusb_context *log_native;
    struct Usb *log_next;
    struct XlUsbLogListener *log_listener;
    bool log_override;
    bool is_default;
    atomic_uint refs;
    _Atomic(struct XlUsbHotplug *) retired_hotplug;
    atomic_bool poll_notifier_lock;
    struct XlUsbPollNotifiers *poll_notifiers;
#if LIBUSB_API_VERSION >= 0x0100010C
#ifdef _WIN32
    SRWLOCK device_string_lock;
#else
    pthread_mutex_t device_string_lock;
#endif
#endif
    int status;
} Usb;

typedef struct {
    Usb *owner;
    libusb_device_handle *native;
    atomic_uint refs;
    int status;
    bool wrapped;
} Device;

struct XlUsbDeviceRef {
    libusb_device *native;
    Usb *owner;
    Device *wrapped_handle;
};

void xl_usb_retain_context(Usb *context);
struct XlUsbDeviceRef *xl_usb_retain_device(Usb *context, libusb_device *native);
extern _Thread_local unsigned xl_usb_callback_depth;
extern _Thread_local const Usb *xl_usb_transfer_callback_context;
int xl_usb_event_lock_held(const Usb *context);
void xl_usb_hotplug_reap(Usb *context);
void xl_usb_hotplug_dispose(Usb *context);
void xl_usb_poll_notifiers_init(Usb *context);
void xl_usb_poll_notifiers_dispose(Usb *context);
void xl_usb_poll_notifiers_detach(Usb *context);
int xl_usb_device_queries_init(Usb *context);
void xl_usb_device_queries_dispose(Usb *context);
XL_USB_API void xl_usb_dispose(Usb *context);
XL_USB_API void xl_usb_device_close(Device *device);

#endif
