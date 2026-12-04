#ifndef XLANG_LIBUSB_SUPPLEMENT_ABI_H
#define XLANG_LIBUSB_SUPPLEMENT_ABI_H

#include "libusb_binding_abi.h"
#include <__xl_runtime/xrt_decl.h>

typedef struct libusb_interface_association_descriptor XlUsbInterfaceAssociation;
typedef struct libusb_ss_endpoint_companion_descriptor XlUsbEndpointCompanion;
typedef struct libusb_usb_2_0_extension_descriptor XlUsbUsb20Extension;
typedef struct libusb_ss_usb_device_capability_descriptor XlUsbSuperSpeedCapability;
typedef struct {
    uint8_t ssid;
    int exponent;
    int type;
    int direction;
    int protocol;
    uint16_t mantissa;
} XlUsbSublinkAttribute;

void *xl_usb_bos_create(void);
int xl_usb_bos_read(void *result, void *device);
void xl_usb_bos_close(void *result);
const struct libusb_bos_descriptor *xl_usb_bos_view(void *result);
xbytesview xl_usb_bos_capability(const struct libusb_bos_descriptor *bos, unsigned index);
xbytesview xl_usb_capability_payload(xbytesview wire);

int xl_usb_usb20(const char *data, size_t size, XlUsbUsb20Extension *value);
int xl_usb_superspeed(const char *data, size_t size, XlUsbSuperSpeedCapability *value);
int xl_usb_superspeed_plus(const char *data, size_t size,
                           struct libusb_ssplus_usb_device_capability_descriptor **value);
int xl_usb_container_id(const char *data, size_t size, struct libusb_container_id_descriptor **value);
int xl_usb_platform_descriptor(const char *data, size_t size, struct libusb_platform_descriptor **value);
XlUsbSublinkAttribute xl_usb_sublink(const struct libusb_ssplus_usb_device_capability_descriptor *view,
                                    unsigned index);
xbytesview xl_usb_container_uuid(const struct libusb_container_id_descriptor *view);
xbytesview xl_usb_platform_uuid(const struct libusb_platform_descriptor *view);
xbytesview xl_usb_platform_data(const struct libusb_platform_descriptor *view);

int xl_usb_endpoint_companion(const char *data, size_t size, XlUsbEndpointCompanion *value);
int xl_usb_iads(XlUsbDeviceRef *reference, uint8_t index, struct libusb_interface_association_descriptor_array **value);
int xl_usb_active_iads(XlUsbDeviceRef *reference, struct libusb_interface_association_descriptor_array **value);
XlUsbInterfaceAssociation xl_usb_iad_at(const struct libusb_interface_association_descriptor_array *view,
                                       unsigned index);

#endif
