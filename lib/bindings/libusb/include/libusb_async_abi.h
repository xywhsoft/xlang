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

typedef struct XlUsbControlSetup {
    uint8_t bmRequestType;
    uint8_t bRequest;
    uint16_t wValue;
    uint16_t wIndex;
    uint16_t wLength;
} XlUsbControlSetup;

typedef struct XlUsbTransferConfiguration {
    uint8_t flags;
    uint8_t endpoint;
    uint8_t transferType;
    uint8_t input;
    unsigned timeoutMs;
    int length;
    int payloadCapacity;
    int isoPacketCount;
} XlUsbTransferConfiguration;

typedef struct XlUsbIsoPacketDescriptor {
    unsigned length;
    unsigned actualLength;
    int status;
    uint8_t hasResult;
} XlUsbIsoPacketDescriptor;

void *xl_usb_encode_control_setup(uint8_t type, uint8_t request, uint16_t value,
                                  uint16_t index, uint16_t length);
int xl_usb_decode_control_setup(const char *bytes, size_t length, XlUsbControlSetup *result);
int xl_usb_async_control_setup(void *transfer, XlUsbControlSetup *result);
void xl_usb_async_control_data(void *transfer, void **data, size_t *size, int *status);

void *xl_usb_async_read_pipe(void *device, uint8_t endpoint, int size, unsigned timeout, int interrupt);
void *xl_usb_async_write_pipe(void *device, uint8_t endpoint, const char *data, size_t size,
                              unsigned timeout, int interrupt);
void *xl_usb_async_read_control(void *device, uint8_t type, uint8_t request, uint16_t value,
                               uint16_t index, uint16_t size, unsigned timeout);
void *xl_usb_async_write_control(void *device, uint8_t type, uint8_t request, uint16_t value,
                                uint16_t index, const char *data, size_t size, unsigned timeout);
void *xl_usb_async_iso(void *device, uint8_t endpoint, const int *packet_lengths, int count,
                      const char *data, size_t size, unsigned timeout);
void xl_usb_alloc_streams(void *device, uint32_t count, const char *endpoints, size_t endpoint_count,
                          int *status, void **streams);
int xl_usb_streams_close(void *streams);
void xl_usb_streams_abandon(void *streams);
void xl_usb_async_read_stream(void *streams, uint8_t endpoint, uint32_t id, int size,
                              unsigned timeout, int *status, void **transfer);
void xl_usb_async_write_stream(void *streams, uint8_t endpoint, uint32_t id, const char *data,
                               size_t size, unsigned timeout, int *status, void **transfer);
uint32_t xl_usb_async_stream_id(void *transfer);
int xl_usb_async_set_stream_id(void *transfer, uint32_t id);

void *xl_usb_alloc_device_memory(void *device, size_t size);
int xl_usb_device_memory_close(void *memory);
void xl_usb_device_memory_abandon(void *memory);
void xl_usb_device_memory_read(void *memory, size_t offset, size_t length, void **data,
                               size_t *size, int *status);
int xl_usb_device_memory_write(void *memory, size_t offset, const char *data, size_t size);
int xl_usb_async_use_device_memory(void *transfer, void *memory, size_t offset, int copy_outbound);

int xl_usb_endpoint_supports_raw_io(void *device, uint8_t endpoint);
int xl_usb_endpoint_set_raw_io(void *device, uint8_t endpoint, int enabled);
int xl_usb_max_raw_io_transfer_size(void *device, uint8_t endpoint);

int xl_usb_async_submit(void *transfer, XlUsbCompletion callback, void *context,
                        const XlUsbAsyncOwner *owner);
int xl_usb_async_cancel(void *transfer);
int xl_usb_async_wait_begin(void *transfer, int64_t microseconds);
int xl_usb_async_wait_step(void *transfer);
void xl_usb_async_wait_end(void *transfer);
int xl_usb_async_close(void *transfer);
void xl_usb_async_abandon(void *transfer);
int xl_usb_async_pending(void *transfer);
int xl_usb_async_completed(void *transfer);
void *xl_usb_async_retain_device(void *transfer);
XlUsbTransferConfiguration xl_usb_async_configuration(void *transfer);
int xl_usb_async_set_timeout(void *transfer, unsigned timeout);
int xl_usb_async_prepare_read(void *transfer, int length);
int xl_usb_async_prepare_write(void *transfer, const char *data, size_t size);
int xl_usb_async_prepare_control(void *transfer, const XlUsbControlSetup *setup,
                                 const char *data, size_t size);
int xl_usb_async_set_flags(void *transfer, int short_not_ok, int add_zero_packet);
int xl_usb_async_set_iso_packet_lengths(void *transfer, int length);
int xl_usb_async_set_iso_packet_layout(void *transfer, const int *lengths, int count);
int xl_usb_async_iso_packet_descriptor(void *transfer, int index, XlUsbIsoPacketDescriptor *result);
void xl_usb_async_iso_packet_buffer(void *transfer, int index, int simple, void **data,
                                   size_t *size, int *status);
void xl_usb_async_result(void *transfer, int *status, int *actual, void **data, size_t *size,
                         int *error);
int xl_usb_async_packet_count(void *transfer);
/* Serialize with other operations on this transfer. End each successful begin. */
int xl_usb_async_packets_begin(void *transfer);
void xl_usb_async_packets_end(void *transfer);
void xl_usb_async_packet(void *transfer, int index, unsigned *length, unsigned *actual,
                         int *status, void **data, size_t *size, int *error);
int xl_usb_async_handle_events(void *transfer, int64_t milliseconds);
int xl_usb_async_handle_events_us(void *transfer, int64_t microseconds);

int xl_usb_handle_events(void *context, int64_t milliseconds);
int xl_usb_handle_events_us(void *context, int64_t microseconds);
void xl_usb_interrupt_events(void *context);
void xl_usb_next_timeout(void *context, int *available, int64_t *microseconds);

#endif
