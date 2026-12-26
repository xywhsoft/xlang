/* Allocation and ownership regression for the asynchronous bridge.
 * Link the staged libusb for real transfer headers and allocation/free.
 * No device is opened. Stream reservation, DMA and submission are simulated. */
#include "libusb_internal.h"
#include "../include/libusb_async_abi.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned fail_at, failures, live, transfers, dma, streams;
static int submit_error;

static int fail_now(void)
{
    if (!fail_at || --fail_at) return 0;
    ++failures;
    return 1;
}

static void *allocate(size_t n, size_t size)
{
    if (fail_now()) return NULL;
    void *p = calloc(n, size);
    assert(p);
    ++live;
    return p;
}

static void deallocate(void *p)
{
    if (!p) return;
    assert(live);
    --live;
    free(p);
}

static struct libusb_transfer *allocate_transfer(int packets)
{
    if (fail_now()) return NULL;
    struct libusb_transfer *t = libusb_alloc_transfer(packets);
    assert(t);
    ++transfers;
    return t;
}

static void free_transfer(struct libusb_transfer *t)
{
    assert(t && transfers);
    --transfers;
    libusb_free_transfer(t);
}

static int reserve_streams(libusb_device_handle *device, uint32_t count, unsigned char *eps, int n)
{
    assert(device && count == 4 && n == 1 && *eps == 0x81 && !streams);
    if (fail_now()) return LIBUSB_ERROR_NO_MEM;
    ++streams;
    return 2;
}

static int return_streams(libusb_device_handle *device, unsigned char *eps, int n)
{
    assert(device && n == 1 && *eps == 0x81 && streams == 1);
    --streams;
    return 0;
}

static unsigned char *allocate_dma(libusb_device_handle *device, size_t size)
{
    assert(device && size == 64 && !dma);
    if (fail_now()) return NULL;
    ++dma;
    return calloc(1, size);
}

static int free_dma(libusb_device_handle *device, unsigned char *buffer, size_t size)
{
    assert(device && buffer && size == 64 && dma == 1);
    --dma;
    free(buffer);
    return 0;
}

static int submit(struct libusb_transfer *transfer)
{
    assert(transfer && transfer->dev_handle);
    return submit_error;
}

#define malloc(n) allocate(1, (n))
#define calloc(n, size) allocate((n), (size))
#define free(p) deallocate(p)
#define libusb_alloc_transfer allocate_transfer
#define libusb_free_transfer free_transfer
#define libusb_dev_mem_alloc allocate_dma
#define libusb_dev_mem_free free_dma
#define libusb_alloc_streams reserve_streams
#define libusb_free_streams return_streams
#define libusb_submit_transfer submit
#include "libusb_async.c"
#undef malloc
#undef calloc
#undef free

// No system event dispatch is allowed in this fixture.
void xl_usb_retain_context(Usb *ctx) { (void)ctx; abort(); }
void xl_usb_dispose(Usb *ctx) { (void)ctx; abort(); }
void xl_usb_hotplug_reap(Usb *ctx) { (void)ctx; abort(); }
int xl_usb_event_lock_held(const Usb *ctx) { (void)ctx; return 0; }
void xl_usb_device_close(Device *dev)
{
    assert(atomic_fetch_sub(&dev->refs, 1) > 1);
}

static void balanced(Device *dev)
{
    assert(atomic_load(&dev->refs) == 1);
    assert(!fail_at && !live && !transfers && !dma && !streams);
}

static void test_construction(Device *dev)
{
    const int layout[] = {2, 3};
    fail_at = 1;
    assert(!xl_usb_encode_control_setup(0x80, 6, 0x100, 0, 8));
    balanced(dev);
    for (unsigned i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_usb_async_read_pipe(dev, 0x81, 16, 100, 0));
        balanced(dev);
        fail_at = i;
        assert(!xl_usb_async_read_control(dev, 0x80, 6, 0x100, 0, 18, 100));
        balanced(dev);
        fail_at = i;
        assert(!xl_usb_async_iso(dev, 0x81, layout, 2, NULL, 0, 100));
        balanced(dev);
    }

    int status;
    void *pool = dev;
    for (unsigned i = 1; i <= 2; ++i) {
        fail_at = i;
        xl_usb_alloc_streams(dev, 4, "\x81", 1, &status, &pool);
        assert(!pool && status == LIBUSB_ERROR_NO_MEM);
        balanced(dev);
        fail_at = i;
        assert(!xl_usb_alloc_device_memory(dev, 64));
        balanced(dev);
    }

    xl_usb_alloc_streams(dev, 4, "\x81", 1, &status, &pool);
    assert(pool && status == 2 && streams == 1);
    void *t = dev;
    for (unsigned i = 1; i <= 3; ++i) {
        fail_at = i;
        xl_usb_async_read_stream(pool, 0x81, 1, 16, 100, &status, &t);
        assert(!fail_at && !t && status == LIBUSB_ERROR_NO_MEM);
        assert(live == 1 && !transfers && atomic_load(&dev->refs) == 2);
    }
    xl_usb_async_read_stream(pool, 0x81, 1, 16, 100, &status, &t);
    assert(!status && t && xl_usb_streams_close(pool) == LIBUSB_ERROR_BUSY);
    assert(!xl_usb_async_close(t) && !xl_usb_streams_close(pool));
    balanced(dev);
}

static int holds, drops, calls;
static bool allow_hold;

static bool hold(const void *token)
{
    assert(token == &holds);
    if (allow_hold) ++holds;
    return allow_hold;
}

static bool drop(const void *token)
{
    assert(token == &holds && drops < holds);
    ++drops;
    return true;
}

static void complete(int status, int count, void *user)
{
    AsyncTransfer *transfer = user;
    assert(status == LIBUSB_TRANSFER_COMPLETED && count == 3);
    assert(xl_usb_async_completed(transfer) && !transfer->memory->active);
    assert(holds == drops + 1);
    ++calls;
}

static void test_submission(Device *dev, DeviceMemory *memory)
{
    AsyncTransfer *t = xl_usb_async_read_control(dev, 0x80, 6, 0x100, 0, 8, 100);
    assert(t && !xl_usb_async_use_device_memory(t, memory, 0, 0));
    XlUsbAsyncOwner owner = {.Hold = hold, .Drop = drop};
    owner.reference.Data = &holds;
    assert(xl_usb_async_submit(t, complete, t, &owner) == LIBUSB_ERROR_OTHER);
    assert(!memory->active && !holds && !drops && !calls);
    allow_hold = true;
    submit_error = LIBUSB_ERROR_NO_MEM;
    assert(xl_usb_async_submit(t, complete, t, &owner) == LIBUSB_ERROR_NO_MEM);
    assert(!memory->active && holds == 1 && drops == 1 && !calls);
    assert(atomic_load(&t->refs) == 1 && !xl_usb_async_pending(t));
    submit_error = 0;
    assert(!xl_usb_async_submit(t, complete, t, &owner));
    assert(xl_usb_async_close(t) == LIBUSB_ERROR_BUSY && memory->active);
    t->native->status = LIBUSB_TRANSFER_COMPLETED;
    t->native->actual_length = 3;
    memcpy(t->payload, "A17", 3);
    t->native->callback(t->native);
    assert(holds == 2 && drops == 2 && calls == 1);

    int status, actual, error;
    size_t size = 99;
    void *out = dev;
    fail_at = 1;
    xl_usb_async_result(t, &status, &actual, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size && !memory->active);
    xl_usb_async_result(t, &status, &actual, &out, &size, &error);
    assert(!error && !status && actual == 3 && size == 3 && !memcmp(out, "A17", 3));
    deallocate(out);
    fail_at = 1;
    xl_usb_async_control_data(t, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size && !memory->copying);
    xl_usb_async_control_data(t, &out, &size, &error);
    assert(!error && size == 3 && !memcmp(out, "A17", 3));
    deallocate(out);
    assert(!xl_usb_async_close(t));
}

static void test_packets(Device *dev, DeviceMemory *memory)
{
    const int layout[] = {2, 3};
    AsyncTransfer *t = xl_usb_async_iso(dev, 0x81, layout, 2, NULL, 0, 100);
    assert(t && !xl_usb_async_use_device_memory(t, memory, 12, 0));
    assert(!xl_usb_async_submit(t, NULL, NULL, NULL));
    memcpy(t->payload, "ABxyz", 5);
    t->native->iso_packet_desc[1].actual_length = 3;
    t->native->callback(t->native);

    unsigned length, actual;
    int status, error;
    size_t size = 99;
    void *out = dev;
    fail_at = 1;
    xl_usb_async_packet(t, 1, &length, &actual, &status, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size && !memory->active);
    xl_usb_async_packet(t, 1, &length, &actual, &status, &out, &size, &error);
    assert(!error && length == 3 && actual == 3 && size == 3 && !memcmp(out, "xyz", 3));
    deallocate(out);
    // Try to reuse the second packet after the first has been copied.
    AsyncTransfer *overlap = xl_usb_async_read_pipe(dev, 0x81, 3, 100, 0);
    AsyncTransfer *next = xl_usb_async_read_pipe(dev, 0x81, 3, 100, 0);
    assert(overlap && !xl_usb_async_use_device_memory(overlap, memory, 14, 0));
    assert(next && !xl_usb_async_use_device_memory(next, memory, 17, 0));
    t->native->iso_packet_desc[0].actual_length = 2;
    assert(!xl_usb_async_packets_begin(t));
    assert(xl_usb_async_packets_begin(t) == LIBUSB_ERROR_BUSY);
    xl_usb_async_packet(t, 0, &length, &actual, &status, &out, &size, &error);
    assert(!error && size == 2 && !memcmp(out, "AB", 2));
    deallocate(out);
    assert(xl_usb_async_submit(overlap, NULL, NULL, NULL) == LIBUSB_ERROR_BUSY);
    assert(!xl_usb_async_submit(next, NULL, NULL, NULL));
    fail_at = 1;
    xl_usb_async_packet(t, 1, &length, &actual, &status, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size);
    xl_usb_async_packets_end(t);
    assert(!xl_usb_async_submit(overlap, NULL, NULL, NULL));
    assert(xl_usb_async_packets_begin(t) == LIBUSB_ERROR_BUSY);
    overlap->native->callback(overlap->native);
    assert(!xl_usb_async_packets_begin(t));
    xl_usb_async_packet(t, 1, &length, &actual, &status, &out, &size, &error);
    assert(!error && size == 3 && !memcmp(out, "xyz", 3));
    deallocate(out);
    xl_usb_async_packets_end(t);
    next->native->callback(next->native);
    assert(!memory->active && atomic_load(&t->refs) == 1);
    assert(!xl_usb_async_close(next) && !xl_usb_async_close(overlap));

    fail_at = 1;
    xl_usb_async_iso_packet_buffer(t, 1, 0, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size && !memory->copying);
    xl_usb_async_iso_packet_buffer(t, 1, 0, &out, &size, &error);
    assert(!error && size == 3 && !memcmp(out, "xyz", 3));
    deallocate(out);
    assert(!xl_usb_async_close(t));
    fail_at = 1;
    xl_usb_device_memory_read(memory, 14, 3, &out, &size, &error);
    assert(error == LIBUSB_ERROR_NO_MEM && !out && !size && !memory->copying);
    xl_usb_device_memory_read(memory, 14, 3, &out, &size, &error);
    assert(!error && size == 3 && !memcmp(out, "xyz", 3));
    deallocate(out);
}

int main(void)
{
    Device dev = {0};
    dev.native = (libusb_device_handle *)&dev;
    atomic_init(&dev.refs, 1);
    test_construction(&dev);
    DeviceMemory *memory = xl_usb_alloc_device_memory(&dev, 64);
    assert(memory);
    test_submission(&dev, memory);
    test_packets(&dev, memory);
    assert(!xl_usb_device_memory_close(memory));
    balanced(&dev);
    assert(failures == 23);
    puts("libusb async 23 allocation failures, owner refusal and submission rollback ok");
    return 0;
}
