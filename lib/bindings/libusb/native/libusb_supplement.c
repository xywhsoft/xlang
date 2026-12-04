#include <limits.h>
#include <stdlib.h>
#include "libusb_internal.h"
#include "../include/libusb_supplement_abi.h"

typedef struct {
    struct libusb_bos_descriptor *bos;
} BosRead;

XL_USB_API void *xl_usb_bos_create(void)
{
    return calloc(1, sizeof(BosRead));
}

XL_USB_API int xl_usb_bos_read(void *handle, void *device_handle)
{
    BosRead *read = handle;
    Device *device = device_handle;
    if (xl_usb_callback_depth || xl_usb_event_lock_held(device->owner)) return LIBUSB_ERROR_BUSY;
    atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
    int status = libusb_get_bos_descriptor(device->native, &read->bos);
    xl_usb_device_close(device);
    return status;
}

XL_USB_API void xl_usb_bos_close(void *handle)
{
    BosRead *read = handle;
    if (!read) return;
    libusb_free_bos_descriptor(read->bos);
    free(read);
}

XL_USB_API const struct libusb_bos_descriptor *xl_usb_bos_view(void *handle)
{
    const BosRead *read = handle;
    return read->bos;
}

XL_USB_API xbytesview xl_usb_bos_capability(const struct libusb_bos_descriptor *bos, unsigned index)
{
    const struct libusb_bos_dev_capability_descriptor *capability = bos->dev_capability[index];
    return (xbytesview){(const uint8_t *)capability, capability->bLength};
}

static struct libusb_bos_dev_capability_descriptor *capability(const char *data, size_t size)
{
    if (size < LIBUSB_DT_DEVICE_CAPABILITY_SIZE || (uint8_t)data[0] != size ||
        (uint8_t)data[1] != LIBUSB_DT_DEVICE_CAPABILITY) return NULL;
    // These libusb decoders read the input descriptor and allocate their result.
    return (struct libusb_bos_dev_capability_descriptor *)data;
}

XL_USB_API xbytesview xl_usb_capability_payload(xbytesview wire)
{
    const struct libusb_bos_dev_capability_descriptor *cap = capability((const char *)wire.Data, wire.Size);
    if (!cap) return (xbytesview){NULL, 0};
    return (xbytesview){cap->dev_capability_data, wire.Size - LIBUSB_DT_DEVICE_CAPABILITY_SIZE};
}

XL_USB_API int xl_usb_usb20(const char *data, size_t size, XlUsbUsb20Extension *value)
{
    struct libusb_bos_dev_capability_descriptor *cap = capability(data, size);
    if (!cap) return LIBUSB_ERROR_INVALID_PARAM;
    struct libusb_usb_2_0_extension_descriptor *decoded = NULL;
    int status = libusb_get_usb_2_0_extension_descriptor(NULL, cap, &decoded);
    if (status == 0) *value = *decoded;
    libusb_free_usb_2_0_extension_descriptor(decoded);
    return status;
}

XL_USB_API int xl_usb_superspeed(const char *data, size_t size, XlUsbSuperSpeedCapability *value)
{
    struct libusb_bos_dev_capability_descriptor *cap = capability(data, size);
    if (!cap) return LIBUSB_ERROR_INVALID_PARAM;
    struct libusb_ss_usb_device_capability_descriptor *decoded = NULL;
    int status = libusb_get_ss_usb_device_capability_descriptor(NULL, cap, &decoded);
    if (status == 0) *value = *decoded;
    libusb_free_ss_usb_device_capability_descriptor(decoded);
    return status;
}

XL_USB_API int xl_usb_superspeed_plus(const char *data, size_t size,
                                    struct libusb_ssplus_usb_device_capability_descriptor **value)
{
    struct libusb_bos_dev_capability_descriptor *cap = capability(data, size);
    *value = NULL;
    return cap ? libusb_get_ssplus_usb_device_capability_descriptor(NULL, cap, value) : LIBUSB_ERROR_INVALID_PARAM;
}

XL_USB_API int xl_usb_container_id(const char *data, size_t size, struct libusb_container_id_descriptor **value)
{
    struct libusb_bos_dev_capability_descriptor *cap = capability(data, size);
    *value = NULL;
    return cap ? libusb_get_container_id_descriptor(NULL, cap, value) : LIBUSB_ERROR_INVALID_PARAM;
}

XL_USB_API int xl_usb_platform_descriptor(const char *data, size_t size, struct libusb_platform_descriptor **value)
{
    struct libusb_bos_dev_capability_descriptor *cap = capability(data, size);
    *value = NULL;
    return cap ? libusb_get_platform_descriptor(NULL, cap, value) : LIBUSB_ERROR_INVALID_PARAM;
}

XL_USB_API XlUsbSublinkAttribute xl_usb_sublink(const struct libusb_ssplus_usb_device_capability_descriptor *view,
                                              unsigned index)
{
    const struct libusb_ssplus_sublink_attribute *attr = &view->sublinkSpeedAttributes[index];
    return (XlUsbSublinkAttribute){attr->ssid, attr->exponent, attr->type, attr->direction,
                                   attr->protocol, attr->mantissa};
}

XL_USB_API xbytesview xl_usb_container_uuid(const struct libusb_container_id_descriptor *view)
{
    return (xbytesview){view->ContainerID, sizeof(view->ContainerID)};
}

XL_USB_API xbytesview xl_usb_platform_uuid(const struct libusb_platform_descriptor *view)
{
    return (xbytesview){view->PlatformCapabilityUUID, sizeof(view->PlatformCapabilityUUID)};
}

XL_USB_API xbytesview xl_usb_platform_data(const struct libusb_platform_descriptor *view)
{
    return (xbytesview){view->CapabilityData, view->bLength - LIBUSB_BT_PLATFORM_DESCRIPTOR_MIN_SIZE};
}

XL_USB_API int xl_usb_endpoint_companion(const char *data, size_t size, XlUsbEndpointCompanion *value)
{
    if (size > INT_MAX) return LIBUSB_ERROR_INVALID_PARAM;
    // A non-companion descriptor that extends past the end is skipped by libusb.
    // Return the same result without letting its scanner advance out of bounds.
    for (size_t offset = 0; size - offset >= 2;) {
        unsigned length = (uint8_t)data[offset];
        if ((uint8_t)data[offset + 1] == LIBUSB_DT_SS_ENDPOINT_COMPANION || length < 2) break;
        if (length > size - offset) return LIBUSB_ERROR_NOT_FOUND;
        offset += length;
    }
    const struct libusb_endpoint_descriptor endpoint = {.extra = (const uint8_t *)data, .extra_length = (int)size};
    struct libusb_ss_endpoint_companion_descriptor *decoded = NULL;
    int status = libusb_get_ss_endpoint_companion_descriptor(NULL, &endpoint, &decoded);
    if (status == 0) *value = *decoded;
    libusb_free_ss_endpoint_companion_descriptor(decoded);
    return status;
}

XL_USB_API int xl_usb_iads(XlUsbDeviceRef *reference, uint8_t index,
                          struct libusb_interface_association_descriptor_array **value)
{
    *value = NULL;
    return libusb_get_interface_association_descriptors(reference->native, index, value);
}

XL_USB_API int xl_usb_active_iads(XlUsbDeviceRef *reference,
                                 struct libusb_interface_association_descriptor_array **value)
{
    *value = NULL;
    return libusb_get_active_interface_association_descriptors(reference->native, value);
}

XL_USB_API XlUsbInterfaceAssociation xl_usb_iad_at(const struct libusb_interface_association_descriptor_array *view,
                                                  unsigned index)
{
    return view->iad[index];
}
