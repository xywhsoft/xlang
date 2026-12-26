#include "libusb_internal.h"
#include "../include/libusb_async_abi.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <time.h>
#endif

enum { USB_IDLE, USB_PENDING, USB_COMPLETE };

typedef struct {
    XlUsbCompletion callback;
    void *context;
    XlUsbAsyncOwner owner;
} Notification;

typedef struct {
    Device *device;
    atomic_uint refs;
    uint32_t count;
    int endpoint_count;
    unsigned char endpoints[];
} BulkStreams;

typedef struct MemorySlice {
    const unsigned char *start;
    const unsigned char *end;
    struct MemorySlice *next;
} MemorySlice;

typedef struct {
    Device *device;
    atomic_uint refs;
#ifdef _WIN32
    SRWLOCK lock;
#else
    pthread_mutex_t lock;
#endif
    MemorySlice *active;
    bool copying;
    unsigned char *buffer;
    size_t size;
} DeviceMemory;

typedef struct {
    Device *device;
    struct libusb_transfer *native;
    BulkStreams *streams;
    DeviceMemory *memory;
    MemorySlice slice, packet_read;
    bool reading_packets;
    unsigned char *buffer;
    unsigned char *payload;
    size_t capacity;
    int input;
    bool uniform_iso_lengths;
    atomic_uint refs;
    atomic_int state;
    atomic_bool waiting;
    int wait_done;
    int64_t wait_start, wait_limit;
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

static int free_streams(BulkStreams *streams)
{
    return libusb_free_streams(streams->device->native, streams->endpoints, streams->endpoint_count);
}

static void destroy_streams(BulkStreams *streams)
{
    xl_usb_device_close(streams->device);
    free(streams);
}

static void release_streams(BulkStreams *streams)
{
    if (atomic_fetch_sub_explicit(&streams->refs, 1, memory_order_acq_rel) != 1) return;
    free_streams(streams);
    destroy_streams(streams);
}

static int free_memory(DeviceMemory *memory)
{
    return libusb_dev_mem_free(memory->device->native, memory->buffer, memory->size);
}

static void destroy_memory(DeviceMemory *memory)
{
#ifndef _WIN32
    pthread_mutex_destroy(&memory->lock);
#endif
    xl_usb_device_close(memory->device);
    free(memory);
}

static void release_memory(DeviceMemory *memory)
{
    if (atomic_fetch_sub_explicit(&memory->refs, 1, memory_order_acq_rel) != 1) return;
    free_memory(memory);
    destroy_memory(memory);
}

/* The lock only protects the list. Never hold it while allocating,
 * calling libusb or invoking a user callback. Reservations live in a
 * transfer or on the stack of the function taking a result snapshot. */
static void lock_memory(DeviceMemory *memory)
{
#ifdef _WIN32
    AcquireSRWLockExclusive(&memory->lock);
#else
    pthread_mutex_lock(&memory->lock);
#endif
}

static void unlock_memory(DeviceMemory *memory)
{
#ifdef _WIN32
    ReleaseSRWLockExclusive(&memory->lock);
#else
    pthread_mutex_unlock(&memory->lock);
#endif
}

static int begin_memory_copy(DeviceMemory *memory)
{
    lock_memory(memory);
    int idle = !memory->copying && !memory->active;
    if (idle) memory->copying = true;
    unlock_memory(memory);
    return idle;
}

static void end_memory_copy(DeviceMemory *memory)
{
    lock_memory(memory);
    memory->copying = false;
    unlock_memory(memory);
}

static int reserve_slice(AsyncTransfer *transfer, MemorySlice *slice)
{
    DeviceMemory *memory = transfer->memory;
    const unsigned char *start = transfer->buffer;
    const unsigned char *end = transfer->payload + transfer->capacity;
    lock_memory(memory);
    int available = !memory->copying;
    for (MemorySlice *p = memory->active; p && available; p = p->next) {
        if (start != end && p->start != p->end && start < p->end && p->start < end)
            available = 0;
    }
    if (available) {
        *slice = (MemorySlice){start, end, memory->active};
        memory->active = slice;
    }
    unlock_memory(memory);
    return available;
}

static void release_slice(DeviceMemory *memory, MemorySlice *slice)
{
    lock_memory(memory);
    MemorySlice **link = &memory->active;
    while (*link && *link != slice) link = &(*link)->next;
    if (*link) *link = slice->next;
    unlock_memory(memory);
}

static void release_transfer(AsyncTransfer *transfer)
{
    if (atomic_fetch_sub_explicit(&transfer->refs, 1, memory_order_acq_rel) != 1) return;
    libusb_free_transfer(transfer->native);
    if (transfer->memory) release_memory(transfer->memory);
    else free(transfer->buffer);
    if (transfer->streams) release_streams(transfer->streams);
    xl_usb_device_close(transfer->device);
    free(transfer);
}

static void LIBUSB_CALL completed(struct libusb_transfer *native)
{
    AsyncTransfer *transfer = native->user_data;
    Notification notification = transfer->notification;
    transfer->notification = (Notification){0};
    // Both pinned libusb versions dispatch with the event and waiter locks
    // held. Leave this flag set even if the callback submits another request.
    transfer->wait_done = 1;
    const int status = native->status;
    const int actual = native->actual_length;
    if (transfer->memory) release_slice(transfer->memory, &transfer->slice);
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
    atomic_init(&transfer->waiting, false);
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

static void read_control_setup(const struct libusb_control_setup *wire, XlUsbControlSetup *result)
{
    *result = (XlUsbControlSetup){
        .bmRequestType = wire->bmRequestType,
        .bRequest = wire->bRequest,
        .wValue = libusb_le16_to_cpu(wire->wValue),
        .wIndex = libusb_le16_to_cpu(wire->wIndex),
        .wLength = libusb_le16_to_cpu(wire->wLength),
    };
}

XL_USB_API void *xl_usb_encode_control_setup(uint8_t type, uint8_t request, uint16_t value,
                                             uint16_t index, uint16_t length)
{
    unsigned char *wire = malloc(LIBUSB_CONTROL_SETUP_SIZE);
    if (wire) libusb_fill_control_setup(wire, type, request, value, index, length);
    return wire;
}

XL_USB_API int xl_usb_decode_control_setup(const char *bytes, size_t length, XlUsbControlSetup *result)
{
    *result = (XlUsbControlSetup){0};
    if (length < LIBUSB_CONTROL_SETUP_SIZE) return LIBUSB_ERROR_INVALID_PARAM;
    struct libusb_control_setup wire;
    memcpy(&wire, bytes, sizeof(wire));
    read_control_setup(&wire, result);
    return 0;
}

XL_USB_API int xl_usb_async_control_setup(void *handle, XlUsbControlSetup *result)
{
    AsyncTransfer *transfer = handle;
    *result = (XlUsbControlSetup){0};
    if (transfer->native->type != LIBUSB_TRANSFER_TYPE_CONTROL) return LIBUSB_ERROR_INVALID_PARAM;
    DeviceMemory *memory = transfer->memory;
    if (memory && !begin_memory_copy(memory)) return LIBUSB_ERROR_BUSY;
    read_control_setup(libusb_control_transfer_get_setup(transfer->native), result);
    if (memory) end_memory_copy(memory);
    return 0;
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

static void apply_iso_packet_layout(AsyncTransfer *transfer, const int *lengths, int count)
{
    transfer->uniform_iso_lengths = true;
    unsigned offset = 0;
    for (int i = 0; i < count; ++i) {
        transfer->packet_offsets[i] = offset;
        transfer->native->iso_packet_desc[i].length = (unsigned)lengths[i];
        if (lengths[i] != lengths[0]) transfer->uniform_iso_lengths = false;
        offset += (unsigned)lengths[i];
    }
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
    apply_iso_packet_layout(transfer, packet_lengths, count);
    return transfer;
}

XL_USB_API void xl_usb_alloc_streams(void *handle, uint32_t count, const char *endpoints,
                                    size_t endpoint_count, int *status, void **result)
{
    Device *device = handle;
    *result = NULL;
    *status = LIBUSB_ERROR_INVALID_PARAM;
    if (!count || !endpoint_count || endpoint_count > 30) return;
    uint32_t seen = 0;
    for (size_t i = 0; i < endpoint_count; ++i) {
        const unsigned char endpoint = (unsigned char)endpoints[i];
        const unsigned number = endpoint & LIBUSB_ENDPOINT_ADDRESS_MASK;
        if (!number || (endpoint & 0x70)) return;
        const uint32_t bit = UINT32_C(1) << (number + ((endpoint & LIBUSB_ENDPOINT_IN) ? 16 : 0));
        if (seen & bit) return;
        seen |= bit;
    }
    BulkStreams *streams = malloc(sizeof(*streams) + endpoint_count);
    if (!streams) {
        *status = LIBUSB_ERROR_NO_MEM;
        return;
    }
    memcpy(streams->endpoints, endpoints, endpoint_count);
    *status = libusb_alloc_streams(device->native, count, streams->endpoints, (int)endpoint_count);
    if (*status <= 0) {
        free(streams);
        return;
    }
    atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
    atomic_init(&streams->refs, 1);
    streams->device = device;
    streams->count = (uint32_t)*status;
    streams->endpoint_count = (int)endpoint_count;
    *result = streams;
}

XL_USB_API int xl_usb_streams_close(void *handle)
{
    BulkStreams *streams = handle;
    if (atomic_load_explicit(&streams->refs, memory_order_acquire) != 1) return LIBUSB_ERROR_BUSY;
    const int status = free_streams(streams);
    if (!status) destroy_streams(streams);
    return status;
}

XL_USB_API void xl_usb_streams_abandon(void *handle)
{
    if (handle) release_streams(handle);
}

static void stream_transfer(BulkStreams *streams, uint8_t endpoint, uint32_t id, const char *data,
                            size_t size, unsigned timeout, int *status, void **result)
{
    *result = NULL;
    *status = LIBUSB_ERROR_INVALID_PARAM;
    if (!id || id > streams->count || size > INT_MAX ||
        !memchr(streams->endpoints, endpoint, (size_t)streams->endpoint_count)) return;
    const int input = (endpoint & LIBUSB_ENDPOINT_IN) != 0;
    AsyncTransfer *transfer = new_transfer(streams->device, input, size, 0, 0);
    if (!transfer) {
        *status = LIBUSB_ERROR_NO_MEM;
        return;
    }
    if (!input && size) memcpy(transfer->payload, data, size);
    libusb_fill_bulk_stream_transfer(transfer->native, streams->device->native, endpoint, id,
                                     transfer->buffer, (int)size, completed, transfer, timeout);
    atomic_fetch_add_explicit(&streams->refs, 1, memory_order_relaxed);
    transfer->streams = streams;
    *status = 0;
    *result = transfer;
}

XL_USB_API void xl_usb_async_read_stream(void *handle, uint8_t endpoint, uint32_t id, int size,
                                         unsigned timeout, int *status, void **result)
{
    if (!(endpoint & LIBUSB_ENDPOINT_IN)) size = -1;
    stream_transfer(handle, endpoint, id, NULL, (size_t)size, timeout, status, result);
}

XL_USB_API void xl_usb_async_write_stream(void *handle, uint8_t endpoint, uint32_t id, const char *data,
                                          size_t size, unsigned timeout, int *status, void **result)
{
    if (endpoint & LIBUSB_ENDPOINT_IN) size = SIZE_MAX;
    stream_transfer(handle, endpoint, id, data, size, timeout, status, result);
}

XL_USB_API uint32_t xl_usb_async_stream_id(void *handle)
{
    AsyncTransfer *transfer = handle;
    return libusb_transfer_get_stream_id(transfer->native);
}

XL_USB_API int xl_usb_async_set_stream_id(void *handle, uint32_t id)
{
    AsyncTransfer *transfer = handle;
    if (!transfer->streams || !id || id > transfer->streams->count) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    libusb_transfer_set_stream_id(transfer->native, id);
    return 0;
}

XL_USB_API void *xl_usb_alloc_device_memory(void *handle, size_t size)
{
    if (!size) return NULL;
    Device *device = handle;
    DeviceMemory *memory = malloc(sizeof(*memory));
    if (!memory) return NULL;
#ifdef _WIN32
    InitializeSRWLock(&memory->lock);
#else
    if (pthread_mutex_init(&memory->lock, NULL)) {
        free(memory);
        return NULL;
    }
#endif
    memory->buffer = libusb_dev_mem_alloc(device->native, size);
    if (!memory->buffer) {
#ifndef _WIN32
        pthread_mutex_destroy(&memory->lock);
#endif
        free(memory);
        return NULL;
    }
    atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
    memory->device = device;
    memory->size = size;
    atomic_init(&memory->refs, 1);
    memory->active = NULL;
    memory->copying = false;
    return memory;
}

XL_USB_API int xl_usb_device_memory_close(void *handle)
{
    DeviceMemory *memory = handle;
    if (atomic_load_explicit(&memory->refs, memory_order_acquire) != 1) return LIBUSB_ERROR_BUSY;
    const int status = free_memory(memory);
    if (!status) destroy_memory(memory);
    return status;
}

XL_USB_API void xl_usb_device_memory_abandon(void *handle)
{
    if (handle) release_memory(handle);
}

static int memory_range(const DeviceMemory *memory, size_t offset, size_t size)
{
    return offset <= memory->size && size <= memory->size - offset;
}

XL_USB_API int xl_usb_device_memory_write(void *handle, size_t offset, const char *data, size_t size)
{
    DeviceMemory *memory = handle;
    if (!memory_range(memory, offset, size)) return LIBUSB_ERROR_INVALID_PARAM;
    if (!begin_memory_copy(memory)) return LIBUSB_ERROR_BUSY;
    if (size) memcpy(memory->buffer + offset, data, size);
    end_memory_copy(memory);
    return 0;
}

XL_USB_API int xl_usb_async_use_device_memory(void *handle, void *memory_handle, size_t offset,
                                              int copy_outbound)
{
    AsyncTransfer *transfer = handle;
    DeviceMemory *memory = memory_handle;
    if (atomic_load_explicit(&transfer->state, memory_order_acquire) != USB_IDLE || transfer->memory)
        return LIBUSB_ERROR_BUSY;
    const size_t setup = (size_t)(transfer->payload - transfer->buffer);
    if (transfer->device != memory->device ||
        !memory_range(memory, offset, transfer->capacity + setup)) return LIBUSB_ERROR_INVALID_PARAM;
    size_t copy = setup;
    if (!transfer->input && copy_outbound) {
        copy = transfer->native->num_iso_packets ? transfer->capacity : (size_t)transfer->native->length;
    }
    unsigned char *target = memory->buffer + offset;
    if (copy) {
        if (!begin_memory_copy(memory)) return LIBUSB_ERROR_BUSY;
        memcpy(target, transfer->buffer, copy);
        end_memory_copy(memory);
    }
    atomic_fetch_add_explicit(&memory->refs, 1, memory_order_relaxed);
    free(transfer->buffer);
    transfer->memory = memory;
    transfer->buffer = target;
    transfer->payload = target + setup;
    transfer->native->buffer = target;
    return 0;
}

XL_USB_API int xl_usb_endpoint_supports_raw_io(void *handle, uint8_t endpoint)
{
#if LIBUSB_API_VERSION >= 0x0100010C
    return libusb_endpoint_supports_raw_io(((Device *)handle)->native, endpoint);
#else
    (void)handle;
    (void)endpoint;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#endif
}

XL_USB_API int xl_usb_endpoint_set_raw_io(void *handle, uint8_t endpoint, int enabled)
{
#if LIBUSB_API_VERSION >= 0x0100010C
    return libusb_endpoint_set_raw_io(((Device *)handle)->native, endpoint, enabled);
#else
    (void)handle;
    (void)endpoint;
    (void)enabled;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#endif
}

XL_USB_API int xl_usb_max_raw_io_transfer_size(void *handle, uint8_t endpoint)
{
#if LIBUSB_API_VERSION >= 0x0100010C
    return libusb_get_max_raw_io_transfer_size(((Device *)handle)->native, endpoint);
#else
    (void)handle;
    (void)endpoint;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#endif
}

XL_USB_API int xl_usb_async_submit(void *handle, XlUsbCompletion callback, void *context,
                                  const XlUsbAsyncOwner *owner)
{
    AsyncTransfer *transfer = handle;
    if (callback && (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop))
        return LIBUSB_ERROR_INVALID_PARAM;
    const int previous = atomic_exchange_explicit(&transfer->state, USB_PENDING, memory_order_acq_rel);
    if (previous == USB_PENDING) return LIBUSB_ERROR_BUSY;
    DeviceMemory *memory = transfer->memory;
    if (memory && !reserve_slice(transfer, &transfer->slice)) {
        atomic_store_explicit(&transfer->state, previous, memory_order_release);
        return LIBUSB_ERROR_BUSY;
    }
    // The same allocation may have been reused after control preparation.
    // Do not submit a stale direction or size with a different buffer layout.
    if (memory && transfer->native->type == LIBUSB_TRANSFER_TYPE_CONTROL) {
        const struct libusb_control_setup *setup = libusb_control_transfer_get_setup(transfer->native);
        int input = (setup->bmRequestType & LIBUSB_ENDPOINT_IN) != 0;
        if (input != transfer->input ||
            (size_t)transfer->native->length != LIBUSB_CONTROL_SETUP_SIZE + libusb_le16_to_cpu(setup->wLength)) {
            release_slice(memory, &transfer->slice);
            atomic_store_explicit(&transfer->state, previous, memory_order_release);
            return LIBUSB_ERROR_INVALID_PARAM;
        }
    }
    if (callback) {
        if (!owner->Hold(owner->reference.Data)) {
            if (memory) release_slice(memory, &transfer->slice);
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
        if (memory) release_slice(memory, &transfer->slice);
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

static int64_t monotonic_us(void)
{
#ifdef _WIN32
    LARGE_INTEGER ticks, frequency;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&ticks)) return -1;
    return ticks.QuadPart / frequency.QuadPart * 1000000 +
           ticks.QuadPart % frequency.QuadPart * 1000000 / frequency.QuadPart;
#else
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) return -1;
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
#endif
}

/* Only one wait can own the flag at a time. The wait pins the native transfer
 * (and therefore the device and context) even if a callback closes the wrapper.
 * Keep the loop in xlang so thrown callback errors interrupt it immediately. */
XL_USB_API int xl_usb_async_wait_begin(void *handle, int64_t microseconds)
{
    AsyncTransfer *transfer = handle;
    Usb *context = transfer->device->owner;
    if (microseconds < -1) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_callback_depth || xl_usb_event_lock_held(context)) return LIBUSB_ERROR_BUSY;
    if (atomic_exchange_explicit(&transfer->waiting, true, memory_order_acq_rel))
        return LIBUSB_ERROR_BUSY;
    atomic_fetch_add_explicit(&transfer->refs, 1, memory_order_relaxed);
    int status = 0;
    transfer->wait_limit = microseconds;
    transfer->wait_start = microseconds < 0 ? 0 : monotonic_us();
    if (transfer->wait_start < 0) status = LIBUSB_ERROR_OTHER;
    libusb_lock_event_waiters(context->native);
    int state = atomic_load_explicit(&transfer->state, memory_order_acquire);
    if (state == USB_IDLE) status = LIBUSB_ERROR_NOT_FOUND;
    transfer->wait_done = state == USB_COMPLETE;
    libusb_unlock_event_waiters(context->native);
    if (status) {
        atomic_store_explicit(&transfer->waiting, false, memory_order_release);
        release_transfer(transfer);
    }
    return status;
}

static int wait_finished(AsyncTransfer *transfer)
{
    libusb_context *context = transfer->device->owner->native;
    libusb_lock_event_waiters(context);
    int done = transfer->wait_done;
    libusb_unlock_event_waiters(context);
    return done;
}

XL_USB_API int xl_usb_async_wait_step(void *handle)
{
    AsyncTransfer *transfer = handle;
    Usb *context = transfer->device->owner;
    int status;
    if (wait_finished(transfer)) return 0;
    if (transfer->wait_limit < 0) {
        status = libusb_handle_events_completed(context->native, &transfer->wait_done);
    } else {
        const int64_t now = monotonic_us();
        if (now < transfer->wait_start) return LIBUSB_ERROR_OTHER;
        int64_t remaining = transfer->wait_limit - (now - transfer->wait_start);
        struct timeval timeout = xl_usb_poll_timeval(remaining > 0 ? remaining : 0);
        status = libusb_handle_events_timeout_completed(context->native, &timeout, &transfer->wait_done);
    }
    xl_usb_hotplug_reap(context);
    if (status) return status;
    if (wait_finished(transfer)) return 0;
    if (transfer->wait_limit >= 0) {
        const int64_t now = monotonic_us();
        if (now < transfer->wait_start) return LIBUSB_ERROR_OTHER;
        if (now - transfer->wait_start >= transfer->wait_limit) return LIBUSB_ERROR_TIMEOUT;
    }
    return 1;
}

XL_USB_API void xl_usb_async_wait_end(void *handle)
{
    AsyncTransfer *transfer = handle;
    atomic_store_explicit(&transfer->waiting, false, memory_order_release);
    release_transfer(transfer);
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

XL_USB_API void *xl_usb_async_retain_device(void *handle)
{
    const AsyncTransfer *transfer = handle;
    Device *device = transfer->device;
    atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
    return device;
}

XL_USB_API XlUsbTransferConfiguration xl_usb_async_configuration(void *handle)
{
    const AsyncTransfer *transfer = handle;
    const struct libusb_transfer *native = transfer->native;
    return (XlUsbTransferConfiguration){
        .flags = native->flags,
        .endpoint = native->endpoint,
        .transferType = native->type,
        .input = transfer->input,
        .timeoutMs = native->timeout,
        .length = native->length,
        .payloadCapacity = (int)transfer->capacity,
        .isoPacketCount = native->num_iso_packets,
    };
}

XL_USB_API int xl_usb_async_set_timeout(void *handle, unsigned timeout)
{
    AsyncTransfer *transfer = handle;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    transfer->native->timeout = timeout;
    return 0;
}

XL_USB_API int xl_usb_async_prepare_read(void *handle, int length)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    if (!transfer->input || native->type == LIBUSB_TRANSFER_TYPE_CONTROL || native->num_iso_packets ||
        length < 0 || (size_t)length > transfer->capacity) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    native->length = length;
    atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
    return 0;
}

XL_USB_API int xl_usb_async_prepare_write(void *handle, const char *data, size_t size)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    if (transfer->input || native->type == LIBUSB_TRANSFER_TYPE_CONTROL || size > transfer->capacity ||
        (native->num_iso_packets && size != (size_t)native->length)) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    DeviceMemory *memory = transfer->memory;
    if (memory && !begin_memory_copy(memory)) return LIBUSB_ERROR_BUSY;
    if (size) memcpy(transfer->payload, data, size);
    if (memory) end_memory_copy(memory);
    native->length = (int)size;
    atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
    return 0;
}

XL_USB_API int xl_usb_async_prepare_control(void *handle, const XlUsbControlSetup *setup,
                                           const char *data, size_t size)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    const bool input = (setup->bmRequestType & LIBUSB_ENDPOINT_IN) != 0;
    if (native->type != LIBUSB_TRANSFER_TYPE_CONTROL || setup->wLength > transfer->capacity ||
        size != (input ? 0 : setup->wLength)) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    DeviceMemory *memory = transfer->memory;
    if (memory && !begin_memory_copy(memory)) return LIBUSB_ERROR_BUSY;
    libusb_fill_control_setup(transfer->buffer, setup->bmRequestType, setup->bRequest,
                              setup->wValue, setup->wIndex, setup->wLength);
    if (size) memcpy(transfer->payload, data, size);
    if (memory) end_memory_copy(memory);
    transfer->input = input;
    native->length = LIBUSB_CONTROL_SETUP_SIZE + setup->wLength;
    atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
    return 0;
}

XL_USB_API int xl_usb_async_set_flags(void *handle, int short_not_ok, int add_zero_packet)
{
    AsyncTransfer *transfer = handle;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    transfer->native->flags = (short_not_ok ? LIBUSB_TRANSFER_SHORT_NOT_OK : 0) |
                              (add_zero_packet ? LIBUSB_TRANSFER_ADD_ZERO_PACKET : 0);
    return 0;
}

XL_USB_API int xl_usb_async_set_iso_packet_lengths(void *handle, int length)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    const int count = native->num_iso_packets;
    if (native->type != LIBUSB_TRANSFER_TYPE_ISOCHRONOUS || count <= 0 || length < 0 ||
        (size_t)length > transfer->capacity / (unsigned)count)
        return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    libusb_set_iso_packet_lengths(native, (unsigned)length);
    transfer->uniform_iso_lengths = true;
    native->length = length * count;
    for (int i = 0; i < count; ++i)
        transfer->packet_offsets[i] = (unsigned)(i * length);
    atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
    return 0;
}

XL_USB_API int xl_usb_async_set_iso_packet_layout(void *handle, const int *lengths, int count)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    if (native->type != LIBUSB_TRANSFER_TYPE_ISOCHRONOUS || count <= 0 ||
        count != native->num_iso_packets) return LIBUSB_ERROR_INVALID_PARAM;
    if (xl_usb_async_pending(transfer)) return LIBUSB_ERROR_BUSY;
    size_t total = 0;
    for (int i = 0; i < count; ++i) {
        const int length = lengths[i];
        if (length < 0 || (size_t)length > transfer->capacity - total)
            return LIBUSB_ERROR_INVALID_PARAM;
        total += (size_t)length;
    }
    apply_iso_packet_layout(transfer, lengths, count);
    native->length = (int)total;
    atomic_store_explicit(&transfer->state, USB_IDLE, memory_order_release);
    return 0;
}

XL_USB_API int xl_usb_async_iso_packet_descriptor(void *handle, int index,
                                                   XlUsbIsoPacketDescriptor *result)
{
    AsyncTransfer *transfer = handle;
    const struct libusb_transfer *native = transfer->native;
    *result = (XlUsbIsoPacketDescriptor){0};
    if (index < 0 || index >= native->num_iso_packets) return LIBUSB_ERROR_INVALID_PARAM;
    const struct libusb_iso_packet_descriptor *packet = &native->iso_packet_desc[index];
    result->length = packet->length;
    if (xl_usb_async_completed(transfer)) {
        result->actualLength = packet->actual_length;
        result->status = packet->status;
        result->hasResult = 1;
    }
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

XL_USB_API void xl_usb_async_iso_packet_buffer(void *handle, int index, int simple, void **data,
                                               size_t *size, int *status)
{
    AsyncTransfer *transfer = handle;
    struct libusb_transfer *native = transfer->native;
    *data = NULL;
    *size = 0;
    *status = LIBUSB_ERROR_INVALID_PARAM;
    if (native->type != LIBUSB_TRANSFER_TYPE_ISOCHRONOUS || index < 0 ||
        index >= native->num_iso_packets) return;
    if (simple && !transfer->uniform_iso_lengths) return;
    *status = LIBUSB_ERROR_BUSY;
    if (xl_usb_async_pending(transfer) || (transfer->input && !xl_usb_async_completed(transfer)))
        return;
    const struct libusb_iso_packet_descriptor *packet = &native->iso_packet_desc[index];
    const unsigned length = transfer->input ? packet->actual_length : packet->length;
    *status = LIBUSB_ERROR_OVERFLOW;
    if (length > packet->length) return;
    const unsigned char *buffer = simple ? libusb_get_iso_packet_buffer_simple(native, (unsigned)index)
                                         : libusb_get_iso_packet_buffer(native, (unsigned)index);
    if (!buffer) return;
    DeviceMemory *memory = transfer->memory;
    if (memory && !begin_memory_copy(memory)) {
        *status = LIBUSB_ERROR_BUSY;
        return;
    }
    *status = copy_payload(buffer, length, data, size);
    if (memory) end_memory_copy(memory);
}

XL_USB_API void xl_usb_async_control_data(void *handle, void **data, size_t *size, int *status)
{
    AsyncTransfer *transfer = handle;
    *data = NULL;
    *size = 0;
    *status = LIBUSB_ERROR_INVALID_PARAM;
    if (transfer->native->type != LIBUSB_TRANSFER_TYPE_CONTROL) return;
    *status = LIBUSB_ERROR_BUSY;
    if (xl_usb_async_pending(transfer)) return;
    size_t length = (size_t)transfer->native->length - LIBUSB_CONTROL_SETUP_SIZE;
    if (transfer->input) {
        if (!xl_usb_async_completed(transfer)) return;
        const int received = transfer->native->actual_length;
        *status = LIBUSB_ERROR_OVERFLOW;
        if (received < 0 || (size_t)received > length) return;
        length = (size_t)received;
    }
    DeviceMemory *memory = transfer->memory;
    if (memory && !begin_memory_copy(memory)) {
        *status = LIBUSB_ERROR_BUSY;
        return;
    }
    *status = copy_payload(libusb_control_transfer_get_data(transfer->native), length, data, size);
    if (memory) end_memory_copy(memory);
}

XL_USB_API void xl_usb_device_memory_read(void *handle, size_t offset, size_t length, void **data,
                                          size_t *size, int *status)
{
    DeviceMemory *memory = handle;
    *data = NULL;
    *size = 0;
    *status = LIBUSB_ERROR_INVALID_PARAM;
    if (!memory_range(memory, offset, length)) return;
    *status = LIBUSB_ERROR_BUSY;
    if (!begin_memory_copy(memory)) return;
    *status = copy_payload(memory->buffer + offset, length, data, size);
    end_memory_copy(memory);
}

static int copy_input(AsyncTransfer *transfer, const unsigned char *from,
                      size_t length, void **data, size_t *size)
{
    DeviceMemory *memory = transfer->memory;
    MemorySlice snapshot;
    if (memory && !reserve_slice(transfer, &snapshot)) return LIBUSB_ERROR_BUSY;
    int status = copy_payload(from, length, data, size);
    if (memory) release_slice(memory, &snapshot);
    return status;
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
        const int setup = native->type == LIBUSB_TRANSFER_TYPE_CONTROL ? LIBUSB_CONTROL_SETUP_SIZE : 0;
        if (*actual < 0 || *actual > native->length - setup) *error = LIBUSB_ERROR_OVERFLOW;
        else *error = copy_input(transfer, transfer->payload, (size_t)*actual, data, size);
    }
}

XL_USB_API int xl_usb_async_packet_count(void *handle)
{
    const AsyncTransfer *transfer = handle;
    return transfer->native->num_iso_packets;
}

// Keep a shared input slice reserved across the entire packet loop. Otherwise
// a different transfer could reuse it after packet i and before packet i + 1.
// As with prepare and submit, callers serialize operations on the same handle.
XL_USB_API int xl_usb_async_packets_begin(void *handle)
{
    AsyncTransfer *transfer = handle;
    if (!xl_usb_async_completed(transfer) || transfer->reading_packets)
        return LIBUSB_ERROR_BUSY;
    if (!transfer->memory || !transfer->input || !transfer->native->num_iso_packets) return 0;
    if (!reserve_slice(transfer, &transfer->packet_read)) return LIBUSB_ERROR_BUSY;
    atomic_fetch_add_explicit(&transfer->refs, 1, memory_order_relaxed);
    transfer->reading_packets = true;
    return 0;
}

XL_USB_API void xl_usb_async_packets_end(void *handle)
{
    AsyncTransfer *transfer = handle;
    if (transfer->reading_packets) {
        transfer->reading_packets = false;
        release_slice(transfer->memory, &transfer->packet_read);
        release_transfer(transfer);
    }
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
        else {
            const unsigned char *from = transfer->payload + transfer->packet_offsets[index];
            *error = transfer->reading_packets ? copy_payload(from, *actual, data, size)
                                               : copy_input(transfer, from, *actual, data, size);
        }
    }
}

static int handle_events(Usb *context, int64_t microseconds)
{
    if (xl_usb_callback_depth || xl_usb_event_lock_held(context)) return LIBUSB_ERROR_BUSY;
    xl_usb_retain_context(context);
    int result;
    if (microseconds < 0) {
        result = libusb_handle_events(context->native);
    } else {
        struct timeval timeout = xl_usb_poll_timeval(microseconds);
        result = libusb_handle_events_timeout(context->native, &timeout);
    }
    xl_usb_hotplug_reap(context);
    xl_usb_dispose(context);
    return result;
}

XL_USB_API int xl_usb_handle_events(void *handle, int64_t milliseconds)
{
    if (milliseconds < 0) return handle_events(handle, -1);
    if (milliseconds > INT_MAX) milliseconds = INT_MAX;
    return handle_events(handle, milliseconds * 1000);
}

XL_USB_API int xl_usb_handle_events_us(void *handle, int64_t microseconds)
{
    return handle_events(handle, microseconds);
}

XL_USB_API int xl_usb_async_handle_events(void *handle, int64_t milliseconds)
{
    const AsyncTransfer *transfer = handle;
    return xl_usb_handle_events(transfer->device->owner, milliseconds);
}

XL_USB_API int xl_usb_async_handle_events_us(void *handle, int64_t microseconds)
{
    const AsyncTransfer *transfer = handle;
    return handle_events(transfer->device->owner, microseconds);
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
