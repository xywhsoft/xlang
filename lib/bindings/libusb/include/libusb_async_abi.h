#ifndef XLANG_LIBUSB_ASYNC_ABI_H
#define XLANG_LIBUSB_ASYNC_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <__xl_runtime/xrt_decl.h>

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlUsbAsyncOwner;

typedef void (*XlUsbCompletion)(int status, int transferred, void *context);

void *xl_usb_async_read_pipe(void *device, uint8_t endpoint, int size, unsigned timeout, int interrupt);
void *xl_usb_async_write_pipe(void *device, uint8_t endpoint, const char *data, size_t size,
                              unsigned timeout, int interrupt);
void *xl_usb_async_read_control(void *device, uint8_t type, uint8_t request, uint16_t value,
                               uint16_t index, uint16_t size, unsigned timeout);
void *xl_usb_async_write_control(void *device, uint8_t type, uint8_t request, uint16_t value,
                                uint16_t index, const char *data, size_t size, unsigned timeout);
void *xl_usb_async_iso(void *device, uint8_t endpoint, const int *packet_lengths, int count,
                      const char *data, size_t size, unsigned timeout);
int xl_usb_async_submit(void *transfer, XlUsbCompletion callback, void *context,
                        const XlUsbAsyncOwner *owner);
int xl_usb_async_cancel(void *transfer);
int xl_usb_async_close(void *transfer);
void xl_usb_async_abandon(void *transfer);
int xl_usb_async_pending(void *transfer);
int xl_usb_async_completed(void *transfer);
int xl_usb_async_set_flags(void *transfer, int short_not_ok, int add_zero_packet);
void xl_usb_async_result(void *transfer, int *status, int *actual, void **data, size_t *size,
                         int *error);
int xl_usb_async_packet_count(void *transfer);
void xl_usb_async_packet(void *transfer, int index, unsigned *length, unsigned *actual,
                         int *status, void **data, size_t *size, int *error);
int xl_usb_async_handle_events(void *transfer, int64_t milliseconds);

int xl_usb_handle_events(void *context, int64_t milliseconds);
void xl_usb_interrupt_events(void *context);
void xl_usb_next_timeout(void *context, int *available, int64_t *microseconds);

#endif
