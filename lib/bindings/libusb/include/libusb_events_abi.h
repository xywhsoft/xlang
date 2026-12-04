#ifndef XLANG_LIBUSB_EVENTS_ABI_H
#define XLANG_LIBUSB_EVENTS_ABI_H

#include "libusb_binding_abi.h"
#include "libusb_async_abi.h"

typedef struct XlUsbHotplug XlUsbHotplug;
typedef struct libusb_pollfd XlUsbPollDescriptor;
typedef int (*XlUsbHotplugCallback)(void *event_device, int event, void *context);
typedef int (*XlUsbEventAction)(void *context);
typedef void (*XlUsbPollAdded)(int fd, short events, void *context);
typedef void (*XlUsbPollRemoved)(int fd, void *context);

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
int xl_usb_set_poll_notifiers(void *context,
                              XlUsbPollAdded added, void *added_data, const XlUsbAsyncOwner *added_owner,
                              XlUsbPollRemoved removed, void *removed_data, const XlUsbAsyncOwner *removed_owner);

int xl_usb_with_event_lock(void *context, int try_only, XlUsbEventAction action, void *userdata);
int xl_usb_with_waiters_lock(void *context, XlUsbEventAction action, void *userdata);
int xl_usb_event_handler_active(void *context);
int xl_usb_event_handling_ok(void *context);
int xl_usb_handle_events_locked(void *context, int64_t microseconds);
int xl_usb_wait_for_event(void *context, int64_t microseconds);
void *xl_usb_event_completion_create(void *context, int complete);
void xl_usb_event_completion_close(void *completion);
int xl_usb_event_completion_get(void *completion);
int xl_usb_event_completion_set(void *completion, int complete);
int xl_usb_event_completion_handle_events(void *completion, int64_t microseconds);

#endif
