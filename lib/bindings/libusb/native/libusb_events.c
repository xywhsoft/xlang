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

typedef struct EventScope {
    const Usb *context;
    const struct EventScope *previous;
    int waiters;
} EventScope;

static _Thread_local const EventScope *held_events;

static const EventScope *event_scope(const Usb *context)
{
    for (const EventScope *scope = held_events; scope; scope = scope->previous) {
        if (scope->context == context) return scope;
    }
    return NULL;
}

int xl_usb_event_lock_held(const Usb *context)
{
    return event_scope(context) != NULL;
}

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
        xl_usb_callback_depth || xl_usb_event_lock_held(context) ||
        libusb_try_lock_events(context->native)) return;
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
    const EventScope *held = event_scope(context);
    if (xl_usb_callback_depth || (held && held->waiters)) return;
    if (!held && libusb_try_lock_events(context->native)) return;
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
    if (!held) libusb_unlock_events(context->native);
#endif
}

XL_USB_API XlUsbPollDescriptor xl_usb_poll_descriptor(void *list, size_t index)
{
    return ((const XlUsbPollDescriptor *)list)[index];
}

static int with_event_scope(Usb *context, int try_only, int waiters, XlUsbEventAction action,
                            void *userdata)
{
    if (!action) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_callback_depth || xl_usb_event_lock_held(context)) return LIBUSB_ERROR_BUSY;
    xl_usb_retain_context(context);
    int status;
    if (waiters) {
        libusb_lock_event_waiters(context->native);
    } else if (try_only) {
        if (libusb_try_lock_events(context->native)) {
            xl_usb_dispose(context);
            return LIBUSB_ERROR_BUSY;
        }
    } else {
        libusb_lock_events(context->native);
    }

    const EventScope scope = {context, held_events, waiters};
    held_events = &scope;
    status = action(userdata);
    held_events = scope.previous;
    if (waiters) libusb_unlock_event_waiters(context->native);
    else libusb_unlock_events(context->native);
    xl_usb_hotplug_reap(context);
    xl_usb_dispose(context);
    return status;
}

XL_USB_API int xl_usb_with_event_lock(void *context, int try_only, XlUsbEventAction action,
                                      void *userdata)
{
    return with_event_scope(context, try_only, 0, action, userdata);
}

XL_USB_API int xl_usb_with_waiters_lock(void *context, XlUsbEventAction action, void *userdata)
{
    return with_event_scope(context, 0, 1, action, userdata);
}

XL_USB_API int xl_usb_event_handler_active(void *handle)
{
    const Usb *context = handle;
    return libusb_event_handler_active(context->native);
}

XL_USB_API int xl_usb_event_handling_ok(void *handle)
{
    const Usb *context = handle;
    const EventScope *scope = event_scope(context);
    if (!scope || scope->waiters) return LIBUSB_ERROR_BUSY;
    return libusb_event_handling_ok(context->native);
}

XL_USB_API int xl_usb_handle_events_locked(void *handle, int64_t microseconds)
{
    const Usb *context = handle;
    const EventScope *scope = event_scope(context);
    if (!scope || scope->waiters || xl_usb_callback_depth) return LIBUSB_ERROR_BUSY;
    if (microseconds < 0) return LIBUSB_ERROR_INVALID_PARAM;
    struct timeval timeout = xl_usb_poll_timeval(microseconds);
    return libusb_handle_events_locked(context->native, &timeout);
}

XL_USB_API int xl_usb_wait_for_event(void *handle, int64_t microseconds)
{
    const Usb *context = handle;
    const EventScope *scope = event_scope(context);
    if (!scope || !scope->waiters || xl_usb_callback_depth) return LIBUSB_ERROR_BUSY;
    if (microseconds < 0) return libusb_wait_for_event(context->native, NULL);
#ifdef _WIN32
    /* The Windows condition wait also multiplies seconds in signed long. */
    while (microseconds > XL_USB_MAX_POLL_US) {
        struct timeval slice = xl_usb_timeval_from_us(XL_USB_MAX_POLL_US);
        const int result = libusb_wait_for_event(context->native, &slice);
        if (result != 1) return result;
        microseconds -= XL_USB_MAX_POLL_US;
    }
#endif
    struct timeval timeout = xl_usb_timeval_from_us(microseconds);
    return libusb_wait_for_event(context->native, &timeout);
}

typedef struct {
    Usb *context;
    atomic_uint refs;
    int complete;
} EventCompletion;

XL_USB_API void *xl_usb_event_completion_create(void *handle, int complete)
{
    Usb *context = handle;
    EventCompletion *flag = malloc(sizeof(*flag));
    if (!flag) return NULL;
    flag->context = context;
    atomic_init(&flag->refs, 1);
    flag->complete = complete != 0;
    xl_usb_retain_context(context);
    return flag;
}

XL_USB_API void xl_usb_event_completion_close(void *handle)
{
    EventCompletion *flag = handle;
    if (!flag || atomic_fetch_sub_explicit(&flag->refs, 1, memory_order_acq_rel) != 1) return;
    xl_usb_dispose(flag->context);
    free(flag);
}

XL_USB_API int xl_usb_event_completion_get(void *handle)
{
    const EventCompletion *flag = handle;
    const Usb *context = flag->context;
    const EventScope *scope = event_scope(context);
    if (xl_usb_transfer_callback_context == context || (scope && scope->waiters)) return flag->complete;
    libusb_lock_event_waiters(context->native);
    const int complete = flag->complete;
    libusb_unlock_event_waiters(context->native);
    return complete;
}

XL_USB_API int xl_usb_event_completion_set(void *handle, int complete)
{
    EventCompletion *flag = handle;
    const Usb *context = flag->context;
    // Both pinned libusb versions already hold the events and waiters locks
    // while invoking transfer callbacks. Elsewhere acquire the second lock
    // while the caller's event scope protects the other reader.
    if (xl_usb_transfer_callback_context == context) {
        flag->complete = complete != 0;
        return 0;
    }
    const EventScope *scope = event_scope(context);
    if (!scope || scope->waiters) return LIBUSB_ERROR_BUSY;
    libusb_lock_event_waiters(context->native);
    flag->complete = complete != 0;
    libusb_unlock_event_waiters(context->native);
    return 0;
}

XL_USB_API int xl_usb_event_completion_handle_events(void *handle, int64_t microseconds)
{
    EventCompletion *flag = handle;
    Usb *context = flag->context;
    if (xl_usb_callback_depth || xl_usb_event_lock_held(context)) return LIBUSB_ERROR_BUSY;
    atomic_fetch_add_explicit(&flag->refs, 1, memory_order_relaxed);
    int status;
    if (microseconds < 0) {
        status = libusb_handle_events_completed(context->native, &flag->complete);
    } else {
        struct timeval timeout = xl_usb_poll_timeval(microseconds);
        status = libusb_handle_events_timeout_completed(context->native, &timeout, &flag->complete);
    }
    xl_usb_hotplug_reap(context);
    xl_usb_event_completion_close(flag);
    return status;
}
