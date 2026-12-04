#include <stdlib.h>
#include "libusb_internal.h"
#include "../include/libusb_events_abi.h"

typedef struct XlUsbPollNotifiers {
    atomic_uint refs;
    XlUsbPollAdded added;
    XlUsbPollRemoved removed;
    void *added_data;
    void *removed_data;
    XlUsbAsyncOwner added_owner;
    XlUsbAsyncOwner removed_owner;
} PollNotifiers;

static void drop_notifiers(PollNotifiers *notifiers)
{
    if (!notifiers || atomic_fetch_sub_explicit(&notifiers->refs, 1, memory_order_acq_rel) != 1) return;
    if (notifiers->added_owner.Drop) notifiers->added_owner.Drop(notifiers->added_owner.reference.Data);
    if (notifiers->removed_owner.Drop) notifiers->removed_owner.Drop(notifiers->removed_owner.reference.Data);
    free(notifiers);
}

#ifndef _WIN32
static void lock_notifiers(Usb *context)
{
    while (atomic_exchange_explicit(&context->poll_notifier_lock, true, memory_order_acquire)) {}
}

static void unlock_notifiers(Usb *context)
{
    atomic_store_explicit(&context->poll_notifier_lock, false, memory_order_release);
}

static PollNotifiers *hold_snapshot(Usb *context)
{
    lock_notifiers(context);
    PollNotifiers *notifiers = context->poll_notifiers;
    if (notifiers) atomic_fetch_add_explicit(&notifiers->refs, 1, memory_order_relaxed);
    unlock_notifiers(context);
    return notifiers;
}

static void LIBUSB_CALL notify_added(int fd, short events, void *userdata)
{
    PollNotifiers *notifiers = hold_snapshot(userdata);
    if (notifiers && notifiers->added) {
        ++xl_usb_callback_depth;
        notifiers->added(fd, events, notifiers->added_data);
        --xl_usb_callback_depth;
    }
    drop_notifiers(notifiers);
}

static void LIBUSB_CALL notify_removed(int fd, void *userdata)
{
    PollNotifiers *notifiers = hold_snapshot(userdata);
    if (notifiers && notifiers->removed) {
        ++xl_usb_callback_depth;
        notifiers->removed(fd, notifiers->removed_data);
        --xl_usb_callback_depth;
    }
    drop_notifiers(notifiers);
}

static int hold_owner(XlUsbAsyncOwner *saved, const XlUsbAsyncOwner *owner)
{
    if (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop) return LIBUSB_ERROR_INVALID_PARAM;
    if (!owner->Hold(owner->reference.Data)) return LIBUSB_ERROR_OTHER;
    *saved = *owner;
    return 0;
}
#endif

void xl_usb_poll_notifiers_init(Usb *context)
{
#ifdef _WIN32
    (void)context;
#else
    atomic_init(&context->poll_notifier_lock, false);
    // libusb's setter writes three fields without synchronizing with dispatch.
    // Install its stable callbacks before publishing the context to callers.
    libusb_set_pollfd_notifiers(context->native, notify_added, notify_removed, context);
#endif
}

void xl_usb_poll_notifiers_dispose(Usb *context)
{
    // On successful initialization libusb_exit has finished its notifications.
    drop_notifiers(context->poll_notifiers);
}

void xl_usb_poll_notifiers_detach(Usb *context)
{
#ifdef _WIN32
    (void)context;
#else
    libusb_set_pollfd_notifiers(context->native, NULL, NULL, NULL);
#endif
}

XL_USB_API int xl_usb_set_poll_notifiers(void *handle,
    XlUsbPollAdded added, void *added_data, const XlUsbAsyncOwner *added_owner,
    XlUsbPollRemoved removed, void *removed_data, const XlUsbAsyncOwner *removed_owner)
{
#ifdef _WIN32
    (void)handle;
    (void)added; (void)added_data; (void)added_owner;
    (void)removed; (void)removed_data; (void)removed_owner;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#else
    Usb *context = handle;
    PollNotifiers *next = NULL;
    if (added || removed) {
        next = calloc(1, sizeof(*next));
        if (!next) return LIBUSB_ERROR_NO_MEM;
        atomic_init(&next->refs, 1);
        int status = added ? hold_owner(&next->added_owner, added_owner) : 0;
        if (!status && removed) status = hold_owner(&next->removed_owner, removed_owner);
        if (status) {
            drop_notifiers(next);
            return status;
        }
        next->added = added;
        next->removed = removed;
        next->added_data = added_data;
        next->removed_data = removed_data;
    }
    lock_notifiers(context);
    PollNotifiers *previous = context->poll_notifiers;
    context->poll_notifiers = next;
    unlock_notifiers(context);
    drop_notifiers(previous);
    return 0;
#endif
}
