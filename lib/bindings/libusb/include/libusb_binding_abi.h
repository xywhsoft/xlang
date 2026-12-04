#ifndef XL_LIBUSB_BINDING_ABI_H
#define XL_LIBUSB_BINDING_ABI_H
#include <stddef.h>
#include <libusb.h>

typedef struct XlUsbDeviceRef XlUsbDeviceRef;
typedef struct libusb_device_descriptor XlUsbDeviceDescriptor;
typedef struct libusb_init_option libusb_init_option;
void *xl_usb_create_with_options(const libusb_init_option *options, int count);
int xl_usb_set_log_level(void *context, int level);
int xl_usb_set_backend_option(void *context, int option);
int xl_usb_set_locale(const char *locale);
const char *xl_usb_error_message(int status);

void xl_usb_scan(void *context, void **scan, size_t *size, int *status);
void xl_usb_scan_free(void *scan);
/* The caller bounds index by the size returned by xl_usb_scan. */
XlUsbDeviceRef *xl_usb_scan_at(void *context, void *scan, size_t index);
void xl_usb_ref_close(XlUsbDeviceRef *device);
void *xl_usb_ref_open(XlUsbDeviceRef *device);
void *xl_usb_device_allocate(void);
int xl_usb_ref_open_prepared(void *device, XlUsbDeviceRef *reference);
int xl_usb_open_prepared(void *device, void *context, unsigned vid, unsigned pid);
int xl_usb_wrap_sys_device_prepared(void *device, void *context, intptr_t system_handle);
int xl_usb_ref_descriptor(XlUsbDeviceRef *device, struct libusb_device_descriptor *descriptor);
unsigned xl_usb_ref_bus(XlUsbDeviceRef *device);
unsigned xl_usb_ref_address(XlUsbDeviceRef *device);
unsigned xl_usb_ref_port(XlUsbDeviceRef *device);
int xl_usb_ref_speed(XlUsbDeviceRef *device);
void xl_usb_ref_ports(XlUsbDeviceRef *device, void **ports, size_t *size, int *status);
void xl_usb_ref_config(XlUsbDeviceRef *device, uint8_t index,
                       struct libusb_config_descriptor **config, int *status);
void xl_usb_ref_active_config(XlUsbDeviceRef *device,
                              struct libusb_config_descriptor **config, int *status);
void xl_usb_ref_config_by_value(XlUsbDeviceRef *device, uint8_t value,
                                struct libusb_config_descriptor **config, int *status);
void xl_usb_config_free(struct libusb_config_descriptor *config);
const struct libusb_interface *xl_usb_config_interface(const struct libusb_config_descriptor *config,
                                                      size_t index);
const struct libusb_interface_descriptor *xl_usb_interface_alt(const struct libusb_interface *interface,
                                                              size_t index);
const struct libusb_endpoint_descriptor *xl_usb_alt_endpoint(const struct libusb_interface_descriptor *alt,
                                                            size_t index);

libusb_device_handle *xl_usb_handle(void *device);
void *xl_usb_write(void *device, unsigned endpoint, const char *data, size_t size, unsigned timeout);
void *xl_usb_read_interrupt(libusb_device_handle *device, uint8_t endpoint, int size, unsigned timeout);
void *xl_usb_write_interrupt(libusb_device_handle *device, uint8_t endpoint, const char *data,
                             size_t size, unsigned timeout);
void *xl_usb_read_control(libusb_device_handle *device, uint8_t type, uint8_t request,
                          uint16_t value, uint16_t index, uint16_t size, unsigned timeout);
void *xl_usb_write_control(libusb_device_handle *device, uint8_t type, uint8_t request,
                           uint16_t value, uint16_t index, const char *data, size_t size,
                           unsigned timeout);
void *xl_usb_read_descriptor(libusb_device_handle *device, uint8_t type, uint8_t index, uint16_t size);
void *xl_usb_read_string_descriptor(libusb_device_handle *device, uint8_t index,
                                    uint16_t language, uint16_t size);
void *xl_usb_read_ascii_string_descriptor(libusb_device_handle *device, uint8_t index, int size);
#endif
