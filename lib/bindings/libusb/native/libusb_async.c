#include "libusb_internal.h"
#include "../include/libusb_async_abi.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

enum { USB_IDLE, USB_PENDING, USB_COMPLETE };

typedef struct {
    XlUsbCompletion callback;
    void *context;
    XlUsbAsyncOwner owner;
} Notification;

typedef struct {
    Device *device;
    struct libusb_transfer *native;
    unsigned char *buffer;
    unsigned char *payload;
    size_t capacity;
    int input;
    atomic_uint refs;
    atomic_int state;
    Notification notification;
    unsigned packet_offsets[];
} AsyncTransfer;

_Thread_local unsigned xl_usb_callback_depth;
_Thread_local const Usb *xl_usb_transfer_callback_context;

static void drop_notification(const Notification *notification)
{
    if (notification->owner.Drop)
        notification->owner.Drop(notification->owner.reference.Data);
}

static void release_transfer(AsyncTransfer *transfer)
{
    if (atomic_fetch_sub_explicit(&transfer->refs, 1, memory_order_acq_rel) != 1) return;
    libusb_free_transfer(transfer->native);
    free(transfer->buffer);
    xl_usb_device_close(transfer->device);
    free(transfer);
}

static void LIBUSB_CALL completed(struct libusb_transfer *native)
{
    AsyncTransfer *transfer = native->user_data;
    Notification notification = transfer->notification;
    transfer->notification = (Notification){0};
    const int status = native->status;
    const int actual = native->actual_length;
    atomic_store_explicit(&transfer->state, USB_COMPLETE, memory_order_release);
    const Usb *previous = xl_usb_transfer_callback_context;
    xl_usb_transfer_callback_context = transfer->device->owner;
    ++xl_usb_callback_depth;
    if (notification.callback) notification.callback(status, actual, notification.context);
    drop_notification(&notification);
    release_transfer(transfer);
    --xl_usb_callback_depth;
    xl_usb_transfer_callback_context = previous;
}

static AsyncTransfer *new_transfer(Device *device, int input, size_t capacity, size_t setup,
                                   int packets)
{
    if (capacity > (size_t)INT_MAX - setup || packets < 0 ||
        (size_t)packets > (SIZE_MAX - sizeof(AsyncTransfer)) / sizeof(unsigned)) return NULL;
    AsyncTransfer *transfer = calloc(1, sizeof(*transfer) + (size_t)packets * sizeof(unsigned));
    if (!transfer) return NULL;
    transfer->native = libusb_alloc_transfer(packets);
    if (!transfer->native) {
        free(transfer);
        return NULL;
    }
    const size_t size = capacity + setup;
    transfer->buffer = malloc(size ? size : 1);
    if (!transfer->buffer) {
        libusb_free_transfer(transfer->native);
        free(transfer);
        return NULL;
    }
    atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
    transfer->device = device;
    transfer->payload = transfer->buffer + setup;
    transfer->capacity = capacity;
    transfer->input = input;
    atomic_init(&transfer->refs, 1);
    atomic_init(&transfer->state, USB_IDLE);
    return transfer;
}

static AsyncTransfer *pipe_transfer(Device *device, uint8_t endpoint, const char *data,
                                    size_t size, unsigned timeout, int interrupt)
{
    const int input = (endpoint & LIBUSB_ENDPOINT_IN) != 0;
    AsyncTransfer *transfer = new_transfer(device, input, size, 0, 0);
    if (!transfer) return NULL;
    if (!input && size) memcpy(transfer->payload, data, size);
    if (interrupt)
        libusb_fill_interrupt_transfer(transfer->native, device->native, endpoint, transfer->buffer,
                                       (int)size, completed, transfer, timeout);
    else
        libusb_fill_bulk_transfer(transfer->native, device->native, endpoint, transfer->buffer,
                                  (int)size, completed, transfer, timeout);
    return transfer;
}

XL_USB_API void *xl_usb_async_read_pipe(void *device, uint8_t endpoint, int size,
                                        unsigned timeout, int interrupt)
{
    if (size < 0 || !(endpoint & LIBUSB_ENDPOINT_IN)) return NULL;
    return pipe_transfer(device, endpoint, NULL, (size_t)size, timeout, interrupt);
}

XL_USB_API void *xl_usb_async_write_pipe(void *device, uint8_t endpoint, const char *data,
                                         size_t size, unsigned timeout, int interrupt)
{
    if (endpoint & LIBUSB_ENDPOINT_IN) return NULL;
    return pipe_transfer(device, endpoint, data, size, timeout, interrupt);
}

static AsyncTransfer *control_transfer(Device *device, uint8_t type, uint8_t request,
                                       uint16_t value, uint16_t index, const char *data,
                                       size_t size, unsigned timeout)
{
    if (size > UINT16_MAX) return NULL;
    const int input = (type & LIBUSB_ENDPOINT_IN) != 0;
    AsyncTransfer *transfer = new_transfer(device, input, size, LIBUSB_CONTROL_SETUP_SIZE, 0);
    if (!transfer) return NULL;
    if (!input && size) memcpy(transfer->payload, data, size);
    libusb_fill_control_setup(transfer->buffer, type, request, value, index, (uint16_t)size);
    libusb_fill_control_transfer(transfer->native, device->native, transfer->buffer, completed,
                                 transfer, timeout);
    return transfer;
}

XL_USB_API void *xl_usb_async_read_control(void *device, uint8_t type, uint8_t request,
                                           uint16_t value, uint16_t index, uint16_t size, unsigned timeout)
{
    if (!(type & LIBUSB_ENDPOINT_IN)) return NULL;
    return control_transfer(device, type, request, value, index, NULL, size, timeout);
}

XL_USB_API void *xl_usb_async_write_control(void *device, uint8_t type, uint8_t request,
                                            uint16_t value, uint16_t index, const char *data,
                                            size_t size, unsigned timeout)
{
    if (type & LIBUSB_ENDPOINT_IN) return NULL;
    return control_transfer(device, type, request, value, index, data, size, timeout);
}

XL_USB_API void *xl_usb_async_iso(void *handle, uint8_t endpoint, const int *packet_lengths,
                                  int count, const char *data, size_t size, unsigned timeout)
{
    if (count <= 0) return NULL;
    Device *device = handle;
    const int input = (endpoint & LIBUSB_ENDPOINT_IN) != 0;
    size_t total = 0;
    for (int i = 0; i < count; ++i) {
        const int length = packet_lengths[i];
        if (length < 0 || (size_t)length > (size_t)INT_MAX - total) return NULL;
        total += (size_t)length;
    }
    if (!input && size != total) return NULL;
    AsyncTransfer *transfer = new_transfer(device, input, total, 0, count);
    if (!transfer) return NULL;
    if (!input && size) memcpy(transfer->payload, data, size);
    libusb_fill_iso_transfer(transfer->native, device->native, endpoint, transfer->buffer,
                             (int)total, count, completed, transfer, timeout);
    unsigned offset = 0;
    for (int i = 0; i < count; ++i) {
        transfer->packet_offsets[i] = offset;
        transfer->native->iso_packet_desc[i].length = (unsigned)packet_lengths[i];
        offset += (unsigned)packet_lengths[i];
    }
    return transfer;
}

XL_USB_API int xl_usb_async_submit(void *handle, XlUsbCompletion callback, void *context,
                                  const XlUsbAsyncOwner *owner)
{
    AsyncTransfer *transfer = handle;
    if (callback && (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop))
        return LIBUSB_ERROR_INVALID_PARAM;
    const int previous = atomic_exchange_explicit(&transfer->state, USB_PENDING, memory_order_acq_rel);
    if (previous == USB_PENDING) return LIBUSB_ERROR_BUSY;
    if (callback) {
        if (!owner->Hold(owner->reference.Data)) {
            atomic_store_explicit(&transfer->state, previous, memory_order_release);
            return LIBUSB_ERROR_OTHER;
        }
        transfer->notification = (Notification){callback, context, *owner};
    }
    atomic_fetch_add_explicit(&transfer->refs, 1, memory_order_relaxed);
    const int result = libusb_submit_transfer(transfer->native);
    if (result) {
        Notification notification = transfer->notification;
        transfer->notification = (Notification){0};
        atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
        drop_notification(&notification);
        release_transfer(transfer);
    }
    return result;
}

XL_USB_API int xl_usb_async_cancel(void *handle)
{
    AsyncTransfer *transfer = handle;
    if (atomic_load_explicit(&transfer->state, memory_order_acquire) != USB_PENDING)
        return LIBUSB_ERROR_NOT_FOUND;
    return libusb_cancel_transfer(transfer->native);
}

XL_USB_API int xl_usb_async_close(void *handle)
{
    AsyncTransfer *transfer = handle;
    if (atomic_load_explicit(&transfer->state, memory_order_acquire) == USB_PENDING)
        return LIBUSB_ERROR_BUSY;
    release_transfer(transfer);
    return 0;
}

XL_USB_API void xl_usb_async_abandon(void *handle)
{
    AsyncTransfer *transfer = handle;
    if (!transfer) return;
    xl_usb_async_cancel(transfer);
    release_transfer(transfer);
}

XL_USB_API int xl_usb_async_pending(void *handle)
{
    AsyncTransfer *transfer = handle;
    return atomic_load_explicit(&transfer->state, memory_order_acquire) == USB_PENDING;
}

XL_USB_API int xl_usb_async_completed(void *handle)
{
    AsyncTransfer *transfer = handle;
    return atomic_load_explicit(&transfer->state, memory_order_acquire) == USB_COMPLETE;
}

XL_USB_API int xl_usb_async_set_flags(void *handle, int short_not_ok, int add_zero_packet)
{
    AsyncTransfer *transfer = handle;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    transfer->native->flags = (short_not_ok ? LIBUSB_TRANSFER_SHORT_NOT_OK : 0) |
                              (add_zero_packet ? LIBUSB_TRANSFER_ADD_ZERO_PACKET : 0);
    return 0;
}

static int copy_payload(const unsigned char *from, size_t length, void **data, size_t *size)
{
    if (!length) return 0;
    void *copy = malloc(length);
    if (!copy) return LIBUSB_ERROR_NO_MEM;
    memcpy(copy, from, length);
    *data = copy;
    *size = length;
    return 0;
}

XL_USB_API void xl_usb_async_result(void *handle, int *status, int *actual, void **data,
                                    size_t *size, int *error)
{
    AsyncTransfer *transfer = handle;
    *data = NULL;
    *size = 0;
    *status = 0;
    *actual = 0;
    *error = LIBUSB_ERROR_BUSY;
    if (!xl_usb_async_completed(transfer)) return;
    const struct libusb_transfer *native = transfer->native;
    *status = native->status;
    *actual = native->actual_length;
    *error = 0;
    if (transfer->input && native->num_iso_packets == 0) {
        if (*actual < 0 || (size_t)*actual > transfer->capacity) *error = LIBUSB_ERROR_OVERFLOW;
        else *error = copy_payload(transfer->payload, (size_t)*actual, data, size);
    }
}

XL_USB_API int xl_usb_async_packet_count(void *handle)
{
    const AsyncTransfer *transfer = handle;
    return transfer->native->num_iso_packets;
}

XL_USB_API void xl_usb_async_packet(void *handle, int index, unsigned *length, unsigned *actual,
                                    int *status, void **data, size_t *size, int *error)
{
    AsyncTransfer *transfer = handle;
    *data = NULL;
    *size = 0;
    *length = 0;
    *actual = 0;
    *status = 0;
    *error = LIBUSB_ERROR_BUSY;
    if (!xl_usb_async_completed(transfer)) return;
    struct libusb_transfer *native = transfer->native;
    if (index < 0 || index >= native->num_iso_packets) {
        *error = LIBUSB_ERROR_INVALID_PARAM;
        return;
    }
    const struct libusb_iso_packet_descriptor *packet = &native->iso_packet_desc[index];
    *length = packet->length;
    *actual = packet->actual_length;
    *status = packet->status;
    *error = 0;
    if (transfer->input) {
        if (*actual > *length) *error = LIBUSB_ERROR_OVERFLOW;
        else *error = copy_payload(transfer->payload + transfer->packet_offsets[index], *actual, data, size);
    }
}

XL_USB_API int xl_usb_handle_events(void *handle, int64_t milliseconds)
{
    Usb *context = handle;
    if (xl_usb_callback_depth || xl_usb_event_lock_held(context)) return LIBUSB_ERROR_BUSY;
    xl_usb_retain_context(context);
    int result;
    if (milliseconds < 0) {
        result = libusb_handle_events(context->native);
    } else {
        struct timeval timeout = {0};
        timeout.tv_sec = (long)(milliseconds / 1000);
        timeout.tv_usec = (long)(milliseconds % 1000) * 1000;
        result = libusb_handle_events_timeout(context->native, &timeout);
    }
    xl_usb_hotplug_reap(context);
    xl_usb_dispose(context);
    return result;
}

XL_USB_API int xl_usb_async_handle_events(void *handle, int64_t milliseconds)
{
    const AsyncTransfer *transfer = handle;
    return xl_usb_handle_events(transfer->device->owner, milliseconds);
}

XL_USB_API void xl_usb_interrupt_events(void *handle)
{
    const Usb *context = handle;
    libusb_interrupt_event_handler(context->native);
}

XL_USB_API void xl_usb_next_timeout(void *handle, int *available, int64_t *microseconds)
{
    const Usb *context = handle;
    struct timeval timeout = {0};
    *available = libusb_get_next_timeout(context->native, &timeout);
    *microseconds = *available > 0 ? (int64_t)timeout.tv_sec * 1000000 + timeout.tv_usec : 0;
}
