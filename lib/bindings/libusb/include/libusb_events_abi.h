#ifndef XLANG_LIBUSB_EVENTS_ABI_H
#define XLANG_LIBUSB_EVENTS_ABI_H

#include "libusb_binding_abi.h"
#include "libusb_async_abi.h"

typedef struct XlUsbHotplug XlUsbHotplug;
typedef struct libusb_pollfd XlUsbPollDescriptor;
typedef int (*XlUsbHotplugCallback)(void *event_device, int event, void *context);

int xl_usb_has_capability(uint32_t capability);
void *xl_usb_hotplug_create(void *context);
int xl_usb_hotplug_register(void *watch, int events, int flags, int vendor, int product,
                            int device_class, XlUsbHotplugCallback callback, void *context,
                            const XlUsbAsyncOwner *owner);
int xl_usb_hotplug_active(void *watch);
int xl_usb_hotplug_handle(void *watch);
void xl_usb_hotplug_close(void *watch);
XlUsbDeviceRef *xl_usb_hotplug_ref(void *event_device);

int xl_usb_poll_handles_timeouts(void *context);
void xl_usb_poll_descriptors(void *context, void **list, size_t *size, int *status);
XlUsbPollDescriptor xl_usb_poll_descriptor(void *list, size_t index);

#endif
