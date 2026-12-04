#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "libusb_internal.h"
#include "../include/libusb_binding_abi.h"

#define API XL_USB_API

typedef struct {
    struct libusb_device_descriptor descriptor;
    unsigned bus;
    unsigned address;
} Info;

typedef struct {
    Info *items;
    size_t count;
    int status;
} List;

typedef struct {
    unsigned char *data;
    int actual;
    int status;
} Transfer;

struct XlUsbDeviceRef {
    libusb_device *native;
    Usb *owner;
};

void xl_usb_retain_context(Usb *context)
{
    atomic_fetch_add_explicit(&context->refs, 1, memory_order_relaxed);
}

API Usb *xl_usb_create(void)
{
    Usb *context = calloc(1, sizeof(*context));
    if (!context) return NULL;
    atomic_init(&context->refs, 1);
    atomic_init(&context->retired_hotplug, NULL);
    context->status = libusb_init_context(&context->native, NULL, 0);
    if (!context->status) xl_usb_poll_notifiers_init(context);
    return context;
}

API void xl_usb_dispose(Usb *context)
{
    if (context && atomic_fetch_sub_explicit(&context->refs, 1, memory_order_acq_rel) == 1) {
        if (!context->status) libusb_exit(context->native);
        xl_usb_poll_notifiers_dispose(context);
        xl_usb_hotplug_dispose(context);
        free(context);
    }
}

API int xl_usb_status(Usb *context)
{
    return context ? context->status : LIBUSB_ERROR_NO_MEM;
}

API const char *xl_usb_error_name(int status) { return libusb_error_name(status); }

API List *xl_usb_list(Usb *context)
{
    List *list = calloc(1, sizeof(*list));
    if (!list) return NULL;
    libusb_device **devices = NULL;
    ssize_t count = libusb_get_device_list(context->native, &devices);
    if (count < 0) {
        list->status = (int)count;
        return list;
    }
    if (count) {
        list->items = calloc((size_t)count, sizeof(*list->items));
        if (!list->items) list->status = LIBUSB_ERROR_NO_MEM;
    }
    if (!list->status) {
        for (ssize_t i = 0; i < count; ++i) {
            Info *info = list->items + list->count;
            int status = libusb_get_device_descriptor(devices[i], &info->descriptor);
            if (status == LIBUSB_ERROR_NO_DEVICE) continue;
            if (status) {
                list->status = status;
                break;
            }
            info->bus = libusb_get_bus_number(devices[i]);
            info->address = libusb_get_device_address(devices[i]);
            ++list->count;
        }
    }
    libusb_free_device_list(devices, 1);
    return list;
}

API unsigned xl_usb_list_count(const List *list) { return (unsigned)list->count; }
API int xl_usb_list_status(const List *list) { return list ? list->status : LIBUSB_ERROR_NO_MEM; }
API const Info *xl_usb_list_get(const List *list, unsigned index) { return list->items + index; }
API void xl_usb_list_free(List *list)
{
    if (list) {
        free(list->items);
        free(list);
    }
}
API unsigned xl_usb_info_vid(const Info *info) { return info->descriptor.idVendor; }
API unsigned xl_usb_info_pid(const Info *info) { return info->descriptor.idProduct; }
API unsigned xl_usb_info_class(const Info *info) { return info->descriptor.bDeviceClass; }
API unsigned xl_usb_info_bus(const Info *info) { return info->bus; }
API unsigned xl_usb_info_address(const Info *info) { return info->address; }

API void xl_usb_scan(void *handle, void **result, size_t *size, int *status)
{
    Usb *context = handle;
    *result = NULL;
    *size = 0;
    libusb_device **devices = NULL;
    const ssize_t count = libusb_get_device_list(context->native, &devices);
    if (count < 0) {
        *status = (int)count;
        return;
    }
    *result = devices;
    *size = (size_t)count;
    *status = 0;
}

API void xl_usb_scan_free(void *list)
{
    if (list) libusb_free_device_list(list, 1);
}

XlUsbDeviceRef *xl_usb_retain_device(Usb *context, libusb_device *native)
{
    XlUsbDeviceRef *device = malloc(sizeof(*device));
    if (!device) return NULL;
    device->native = libusb_ref_device(native);
    device->owner = context;
    xl_usb_retain_context(context);
    return device;
}

API XlUsbDeviceRef *xl_usb_scan_at(void *handle, void *list, size_t index)
{
    libusb_device **devices = list;
    return xl_usb_retain_device(handle, devices[index]);
}

API void xl_usb_ref_close(XlUsbDeviceRef *device)
{
    if (device) {
        libusb_unref_device(device->native);
        xl_usb_dispose(device->owner);
        free(device);
    }
}

API int xl_usb_ref_descriptor(XlUsbDeviceRef *device, struct libusb_device_descriptor *descriptor)
{
    return libusb_get_device_descriptor(device->native, descriptor);
}

API unsigned xl_usb_ref_bus(XlUsbDeviceRef *device) { return libusb_get_bus_number(device->native); }
API unsigned xl_usb_ref_address(XlUsbDeviceRef *device) { return libusb_get_device_address(device->native); }
API unsigned xl_usb_ref_port(XlUsbDeviceRef *device) { return libusb_get_port_number(device->native); }
API int xl_usb_ref_speed(XlUsbDeviceRef *device) { return libusb_get_device_speed(device->native); }

API void xl_usb_ref_ports(XlUsbDeviceRef *device, void **result, size_t *size, int *status)
{
    uint8_t ports[7];
    *result = NULL;
    *size = 0;
    const int count = libusb_get_port_numbers(device->native, ports, sizeof(ports));
    *status = count < 0 ? count : 0;
    if (count <= 0) return;
    void *copy = malloc((size_t)count);
    if (!copy) {
        *status = LIBUSB_ERROR_NO_MEM;
        return;
    }
    memcpy(copy, ports, (size_t)count);
    *result = copy;
    *size = (size_t)count;
}

API void xl_usb_ref_config(XlUsbDeviceRef *device, uint8_t index,
                           struct libusb_config_descriptor **config, int *status)
{
    *config = NULL;
    *status = libusb_get_config_descriptor(device->native, index, config);
}

API void xl_usb_ref_active_config(XlUsbDeviceRef *device, struct libusb_config_descriptor **config,
                                  int *status)
{
    *config = NULL;
    *status = libusb_get_active_config_descriptor(device->native, config);
}

API void xl_usb_ref_config_by_value(XlUsbDeviceRef *device, uint8_t value,
                                    struct libusb_config_descriptor **config, int *status)
{
    *config = NULL;
    *status = libusb_get_config_descriptor_by_value(device->native, value, config);
}

API void xl_usb_config_free(struct libusb_config_descriptor *config)
{
    libusb_free_config_descriptor(config);
}

API const struct libusb_interface *xl_usb_config_interface(const struct libusb_config_descriptor *config,
                                                          size_t index)
{
    return &config->interface[index];
}

API const struct libusb_interface_descriptor *xl_usb_interface_alt(
    const struct libusb_interface *interface, size_t index)
{
    return &interface->altsetting[index];
}

API const struct libusb_endpoint_descriptor *xl_usb_alt_endpoint(
    const struct libusb_interface_descriptor *alt, size_t index)
{
    return &alt->endpoint[index];
}

static void open_device(Device *device, Usb *context, libusb_device *native)
{
    xl_usb_retain_context(context);
    device->status = libusb_open(native, &device->native);
    if (!device->status) device->owner = context;
    else xl_usb_dispose(context);
}

API void *xl_usb_device_allocate(void)
{
    Device *device = calloc(1, sizeof(*device));
    if (device) atomic_init(&device->refs, 1);
    return device;
}

API void *xl_usb_ref_open(XlUsbDeviceRef *reference)
{
    Device *device = xl_usb_device_allocate();
    if (device) xl_usb_ref_open_prepared(device, reference);
    return device;
}

API int xl_usb_ref_open_prepared(void *handle, XlUsbDeviceRef *reference)
{
    Device *device = handle;
    open_device(device, reference->owner, reference->native);
    return device->status;
}

API int xl_usb_open_prepared(void *handle, void *owner, unsigned vid, unsigned pid)
{
    Device *device = handle;
    Usb *context = owner;
    libusb_device **devices = NULL;
    ssize_t count = libusb_get_device_list(context->native, &devices);
    device->status = count < 0 ? (int)count : LIBUSB_ERROR_NOT_FOUND;
    if (count < 0) return device->status;
    xl_usb_retain_context(context);
    for (ssize_t i = 0; i < count; ++i) {
        struct libusb_device_descriptor info;
        if (!libusb_get_device_descriptor(devices[i], &info) &&
            info.idVendor == vid && info.idProduct == pid) {
            open_device(device, context, devices[i]);
            break;
        }
    }
    libusb_free_device_list(devices, 1);
    xl_usb_dispose(context);
    return device->status;
}

API Device *xl_usb_open(Usb *context, unsigned vid, unsigned pid)
{
    Device *device = xl_usb_device_allocate();
    if (device) xl_usb_open_prepared(device, context, vid, pid);
    return device;
}

API void xl_usb_device_close(Device *device)
{
    if (!device || atomic_fetch_sub_explicit(&device->refs, 1, memory_order_acq_rel) != 1) return;
    if (device->native) libusb_close(device->native);
    xl_usb_dispose(device->owner);
    free(device);
}

API int xl_usb_device_status(const Device *device) { return device ? device->status : LIBUSB_ERROR_NO_MEM; }
API int xl_usb_claim(Device *device, int index) { return libusb_claim_interface(device->native, index); }
API int xl_usb_release(Device *device, int index) { return libusb_release_interface(device->native, index); }

API libusb_device_handle *xl_usb_handle(void *handle)
{
    const Device *device = handle;
    return device->native;
}

typedef int (LIBUSB_CALL *PipeTransfer)(libusb_device_handle *, unsigned char, unsigned char *,
                                        int, int *, unsigned int);

static Transfer *input_transfer(int size)
{
    Transfer *transfer = calloc(1, sizeof(*transfer));
    if (!transfer) return NULL;
    if (size < 0) {
        transfer->status = LIBUSB_ERROR_INVALID_PARAM;
    } else {
        transfer->data = malloc(size ? (size_t)size : 1);
        if (!transfer->data) transfer->status = LIBUSB_ERROR_NO_MEM;
    }
    return transfer;
}

static Transfer *read_pipe(libusb_device_handle *device, uint8_t endpoint, int size, unsigned timeout,
                           PipeTransfer submit)
{
    Transfer *transfer = input_transfer(size);
    if (transfer && !transfer->status)
        transfer->status = submit(device, endpoint, transfer->data, size, &transfer->actual, timeout);
    return transfer;
}

static Transfer *write_pipe(libusb_device_handle *device, uint8_t endpoint, const char *data,
                            size_t size, unsigned timeout, PipeTransfer submit)
{
    Transfer *transfer = calloc(1, sizeof(*transfer));
    if (!transfer) return NULL;
    if (size > INT_MAX) {
        transfer->status = LIBUSB_ERROR_INVALID_PARAM;
    } else {
        unsigned char empty = 0;
        transfer->status = submit(device, endpoint, data ? (unsigned char *)data : &empty, (int)size,
                                  &transfer->actual, timeout);
    }
    return transfer;
}

API Transfer *xl_usb_read(Device *device, unsigned endpoint, int size, unsigned timeout)
{
    return read_pipe(device->native, (uint8_t)endpoint, size, timeout, libusb_bulk_transfer);
}

API void *xl_usb_write(void *handle, unsigned endpoint, const char *data, size_t size, unsigned timeout)
{
    return write_pipe(xl_usb_handle(handle), (uint8_t)endpoint, data, size, timeout, libusb_bulk_transfer);
}

API void *xl_usb_read_interrupt(libusb_device_handle *device, uint8_t endpoint, int size, unsigned timeout)
{
    return read_pipe(device, endpoint, size, timeout, libusb_interrupt_transfer);
}

API void *xl_usb_write_interrupt(libusb_device_handle *device, uint8_t endpoint,
                                 const char *data, size_t size, unsigned timeout)
{
    return write_pipe(device, endpoint, data, size, timeout, libusb_interrupt_transfer);
}

static void complete_with_count(Transfer *transfer, int result)
{
    if (result < 0) transfer->status = result;
    else transfer->actual = result;
}

API void *xl_usb_read_control(libusb_device_handle *device, uint8_t type, uint8_t request,
                              uint16_t value, uint16_t index, uint16_t size, unsigned timeout)
{
    Transfer *transfer = input_transfer(size);
    if (transfer && !transfer->status)
        complete_with_count(transfer, libusb_control_transfer(device, type, request, value, index,
                                                              transfer->data, size, timeout));
    return transfer;
}

API void *xl_usb_write_control(libusb_device_handle *device, uint8_t type, uint8_t request,
                               uint16_t value, uint16_t index, const char *data, size_t size,
                               unsigned timeout)
{
    Transfer *transfer = calloc(1, sizeof(*transfer));
    if (!transfer) return NULL;
    if (size > UINT16_MAX) transfer->status = LIBUSB_ERROR_INVALID_PARAM;
    else {
        unsigned char empty = 0;
        complete_with_count(transfer, libusb_control_transfer(device, type, request, value, index,
                                                              data ? (unsigned char *)data : &empty,
                                                              (uint16_t)size, timeout));
    }
    return transfer;
}

API void *xl_usb_read_descriptor(libusb_device_handle *device, uint8_t type, uint8_t index, uint16_t size)
{
    Transfer *transfer = input_transfer(size);
    if (transfer && !transfer->status)
        complete_with_count(transfer, libusb_get_descriptor(device, type, index, transfer->data, size));
    return transfer;
}

API void *xl_usb_read_string_descriptor(libusb_device_handle *device, uint8_t index,
                                        uint16_t language, uint16_t size)
{
    Transfer *transfer = input_transfer(size);
    if (transfer && !transfer->status)
        complete_with_count(transfer, libusb_get_string_descriptor(device, index, language,
                                                                  transfer->data, size));
    return transfer;
}

API void *xl_usb_read_ascii_string_descriptor(libusb_device_handle *device, uint8_t index, int size)
{
    Transfer *transfer = input_transfer(size);
    if (transfer && !transfer->status)
        complete_with_count(transfer, libusb_get_string_descriptor_ascii(device, index, transfer->data, size));
    return transfer;
}

API int xl_usb_transfer_status(const Transfer *result) { return result->status; }
API int xl_usb_transfer_size(const Transfer *result) { return result->actual; }
API void *xl_usb_take(Transfer *result)
{
    void *pointer = result->data;
    result->data = NULL;
    return pointer;
}
API void xl_usb_transfer_free(Transfer *result) { free(result->data); free(result); }
API void xl_usb_buffer_free(void *buffer) { free(buffer); }
