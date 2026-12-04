#include <stdlib.h>
#include "libusb_internal.h"
#include "../include/libusb_events_abi.h"

enum WatchState { WATCH_NEW, WATCH_REGISTERING, WATCH_STOP_REQUESTED, WATCH_ACTIVE, WATCH_INACTIVE };

struct XlUsbHotplug {
    Usb *context;
    atomic_uint refs;
    atomic_int state;
    libusb_hotplug_callback_handle handle;
    XlUsbHotplugCallback callback;
    void *userdata;
    XlUsbAsyncOwner owner;
    XlUsbHotplug *retired_next;
};

typedef struct {
    Usb *context;
    libusb_device *native;
} EventDevice;

static _Thread_local XlUsbHotplug *enumerating;

static void release_watch(XlUsbHotplug *watch)
{
    if (atomic_fetch_sub_explicit(&watch->refs, 1, memory_order_acq_rel) == 1) free(watch);
}

static void release_retired(XlUsbHotplug *list)
{
    while (list) {
        XlUsbHotplug *next = list->retired_next;
        list->owner.Drop(list->owner.reference.Data);
        release_watch(list);
        list = next;
    }
}

static void retire(XlUsbHotplug *watch)
{
    Usb *context = watch->context;
    XlUsbHotplug *head = atomic_load_explicit(&context->retired_hotplug, memory_order_relaxed);
    do {
        watch->retired_next = head;
    } while (!atomic_compare_exchange_weak_explicit(&context->retired_hotplug, &head, watch,
                                                      memory_order_release, memory_order_relaxed));
}

void xl_usb_hotplug_reap(Usb *context)
{
    // Deregistration is deferred by libusb. Wait until its event lock proves
    // no dispatcher can still be about to use a retired callback's userdata.
    if (!atomic_load_explicit(&context->retired_hotplug, memory_order_acquire) ||
        xl_usb_callback_depth || libusb_try_lock_events(context->native)) return;
    XlUsbHotplug *list = atomic_exchange_explicit(&context->retired_hotplug, NULL, memory_order_acquire);
    libusb_unlock_events(context->native);
    release_retired(list);
}

void xl_usb_hotplug_dispose(Usb *context)
{
    // libusb_exit has removed any registrations still queued for deletion.
    release_retired(atomic_exchange_explicit(&context->retired_hotplug, NULL, memory_order_acquire));
}

static int LIBUSB_CALL dispatch_hotplug(libusb_context *native, libusb_device *device,
                                      libusb_hotplug_event event, void *userdata)
{
    (void)native;
    XlUsbHotplug *watch = userdata;
    const int state = atomic_load_explicit(&watch->state, memory_order_acquire);
    if (state != WATCH_ACTIVE && state != WATCH_REGISTERING) return 0;

    EventDevice view = {watch->context, device};
    ++xl_usb_callback_depth;
    const int stop = watch->callback(&view, event, watch->userdata);
    --xl_usb_callback_depth;
    if (!stop || watch == enumerating) return 0;

    int expected = WATCH_REGISTERING;
    if (atomic_compare_exchange_strong(&watch->state, &expected, WATCH_STOP_REQUESTED)) return 0;
    expected = WATCH_ACTIVE;
    if (atomic_compare_exchange_strong(&watch->state, &expected, WATCH_INACTIVE)) {
        retire(watch);
        return 1;
    }
    return 0;
}

XL_USB_API int xl_usb_has_capability(uint32_t capability)
{
    return libusb_has_capability(capability);
}

XL_USB_API void *xl_usb_hotplug_create(void *handle)
{
    Usb *context = handle;
    XlUsbHotplug *watch = calloc(1, sizeof(*watch));
    if (!watch) return NULL;
    watch->context = context;
    atomic_init(&watch->refs, 1);
    atomic_init(&watch->state, WATCH_NEW);
    xl_usb_retain_context(context);
    return watch;
}

XL_USB_API int xl_usb_hotplug_register(void *handle, int events, int flags, int vendor, int product,
                                      int device_class, XlUsbHotplugCallback callback, void *userdata,
                                      const XlUsbAsyncOwner *owner)
{
    XlUsbHotplug *watch = handle;
    Usb *context = watch->context;
    if (!callback || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop)
        return LIBUSB_ERROR_INVALID_PARAM;
    if (!owner->Hold(owner->reference.Data)) return LIBUSB_ERROR_OTHER;
    watch->owner = *owner;
    watch->callback = callback;
    watch->userdata = userdata;
    atomic_fetch_add_explicit(&watch->refs, 1, memory_order_relaxed);
    atomic_store_explicit(&watch->state, WATCH_REGISTERING, memory_order_release);

    XlUsbHotplug *outer = enumerating;
    enumerating = watch;
    int status = libusb_hotplug_register_callback(context->native, events, flags, vendor, product,
                                                  device_class, dispatch_hotplug, watch, &watch->handle);
    enumerating = outer;
    int expected = WATCH_REGISTERING;
    if (!status && atomic_compare_exchange_strong(&watch->state, &expected, WATCH_ACTIVE)) return 0;
    atomic_store_explicit(&watch->state, WATCH_INACTIVE, memory_order_release);
    if (!status) libusb_hotplug_deregister_callback(context->native, watch->handle);
    retire(watch);
    xl_usb_hotplug_reap(context);
    return status;
}

XL_USB_API int xl_usb_hotplug_active(void *handle)
{
    XlUsbHotplug *watch = handle;
    if (!watch || atomic_load_explicit(&watch->state, memory_order_acquire) != WATCH_ACTIVE) return 0;
    return libusb_hotplug_get_user_data(watch->context->native, watch->handle) == watch;
}

XL_USB_API int xl_usb_hotplug_handle(void *handle)
{
    const XlUsbHotplug *watch = handle;
    return watch->handle;
}

XL_USB_API void xl_usb_hotplug_close(void *handle)
{
    XlUsbHotplug *watch = handle;
    if (!watch) return;
    Usb *context = watch->context;
    if (atomic_exchange_explicit(&watch->state, WATCH_INACTIVE, memory_order_acq_rel) == WATCH_ACTIVE) {
        libusb_hotplug_deregister_callback(context->native, watch->handle);
        retire(watch);
    }
    xl_usb_hotplug_reap(context);
    release_watch(watch);
    xl_usb_dispose(context);
}

XL_USB_API XlUsbDeviceRef *xl_usb_hotplug_ref(void *handle)
{
    const EventDevice *event = handle;
    return xl_usb_retain_device(event->context, event->native);
}

XL_USB_API int xl_usb_poll_handles_timeouts(void *handle)
{
    const Usb *context = handle;
    return libusb_pollfds_handle_timeouts(context->native);
}

XL_USB_API void xl_usb_poll_descriptors(void *handle, void **list, size_t *size, int *status)
{
    const Usb *context = handle;
    *list = NULL;
    *size = 0;
#ifdef _WIN32
    (void)context;
    *status = LIBUSB_ERROR_NOT_SUPPORTED;
#else
    *status = LIBUSB_ERROR_BUSY;
    if (xl_usb_callback_depth || libusb_try_lock_events(context->native)) return;
    // libusb's pointer array refers to internal entries freed by its event loop.
    // Copy the values while holding the event lock and free only the array.
    const struct libusb_pollfd **native = libusb_get_pollfds(context->native);
    *status = LIBUSB_ERROR_NO_MEM;
    if (native) {
        size_t count = 0;
        while (native[count]) ++count;
        XlUsbPollDescriptor *copy = count ? calloc(count, sizeof(*copy)) : NULL;
        if (!count || copy) {
            for (size_t i = 0; i < count; ++i) copy[i] = *native[i];
            *list = copy;
            *size = count;
            *status = 0;
        }
        libusb_free_pollfds(native);
    }
    libusb_unlock_events(context->native);
#endif
}

XL_USB_API XlUsbPollDescriptor xl_usb_poll_descriptor(void *list, size_t index)
{
    return ((const XlUsbPollDescriptor *)list)[index];
}
