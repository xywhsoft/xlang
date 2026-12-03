#ifndef XL_LIBUSB_BINDING_ABI_H
#define XL_LIBUSB_BINDING_ABI_H
#include <stddef.h>
void *xl_usb_write(void *device, unsigned endpoint, const char *data, size_t size, unsigned timeout);
#endif
