#ifndef XLANG_LIBUSB_DEVICE_QUERIES_ABI_H
#define XLANG_LIBUSB_DEVICE_QUERIES_ABI_H

#include "libusb_binding_abi.h"
#include <__xl_runtime/xrt_decl.h>

uint32_t xl_usb_native_api_version(void);
xstrview xl_usb_version_rc(const struct libusb_version *version);
xstrview xl_usb_version_description(const struct libusb_version *version);

XlUsbDeviceRef *xl_usb_device_reference(void *device);
int xl_usb_ref_parent(XlUsbDeviceRef *device, XlUsbDeviceRef **parent);
libusb_device *xl_usb_ref_native(XlUsbDeviceRef *device);

int xl_usb_ref_port_numbers(XlUsbDeviceRef *device, int capacity, void **data, size_t *size);
int xl_usb_ref_session_data(XlUsbDeviceRef *device, unsigned long *identity);
int xl_usb_ref_device_string(XlUsbDeviceRef *device, int kind, int capacity, void **text, size_t *size);
int xl_usb_open_first_prepared(void *device, void *context, uint16_t vid, uint16_t pid);

#endif
