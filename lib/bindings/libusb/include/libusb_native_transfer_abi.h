#ifndef XL_LIBUSB_NATIVE_TRANSFER_ABI_H
#define XL_LIBUSB_NATIVE_TRANSFER_ABI_H

#include <libusb.h>
#include <string.h>

typedef unsigned char *XlUsbNativeTransferBuffer;

unsigned char *xl_usb_native_buffer_allocate(size_t length);
void xl_usb_native_buffer_free(unsigned char *buffer);

static inline unsigned char xl_usb_native_buffer_at(unsigned char *buffer, size_t offset)
{
    return buffer[offset];
}

static inline void *xl_usb_native_buffer_pointer(unsigned char *buffer)
{
    return buffer;
}

static inline void xl_usb_native_buffer_copy_from(unsigned char *buffer, size_t offset,
                                                   const char *data, size_t length)
{
    if (length) memcpy(buffer + offset, data, length);
}

static inline struct libusb_iso_packet_descriptor *
xl_usb_native_packet(struct libusb_transfer *transfer, int index)
{
    if (index < 0 || index >= transfer->num_iso_packets) return NULL;
    return &transfer->iso_packet_desc[index];
}

static inline void xl_usb_native_set_callback(struct libusb_transfer *transfer,
                                               libusb_transfer_cb_fn callback)
{
    transfer->callback = callback;
}

static inline void *xl_usb_native_user_data(struct libusb_transfer *transfer)
{
    return transfer->user_data;
}

static inline void xl_usb_native_set_user_data(struct libusb_transfer *transfer, void *data)
{
    transfer->user_data = data;
}

#endif
