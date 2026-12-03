#include <libusb.h>
#include <stdint.h>
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct {
    libusb_context *native;
    unsigned refs;
    int status;
} Usb;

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
    Usb *owner;
    libusb_device_handle *native;
    int status;
} Device;

typedef struct {
    unsigned char *data;
    int actual;
    int status;
} Transfer;

API Usb *xl_usb_create(void)
{
    Usb *context = calloc(1, sizeof(*context));
    if (!context) return NULL;
    context->refs = 1;
    context->status = libusb_init_context(&context->native, NULL, 0);
    return context;
}

API void xl_usb_dispose(Usb *context)
{
    if (context && !--context->refs) {
        if (!context->status) libusb_exit(context->native);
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

API Device *xl_usb_open(Usb *context, unsigned vid, unsigned pid)
{
    Device *device = calloc(1, sizeof(*device));
    if (!device) return NULL;
    libusb_device **devices = NULL;
    ssize_t count = libusb_get_device_list(context->native, &devices);
    device->status = count < 0 ? (int)count : LIBUSB_ERROR_NOT_FOUND;
    if (count < 0) return device;
    for (ssize_t i = 0; i < count; ++i) {
        struct libusb_device_descriptor info;
        if (!libusb_get_device_descriptor(devices[i], &info) &&
            info.idVendor == vid && info.idProduct == pid) {
            device->status = libusb_open(devices[i], &device->native);
            break;
        }
    }
    libusb_free_device_list(devices, 1);
    if (!device->status) {
        device->owner = context;
        ++context->refs;
    }
    return device;
}

API void xl_usb_device_close(Device *device)
{
    if (!device) return;
    if (device->native) libusb_close(device->native);
    xl_usb_dispose(device->owner);
    free(device);
}

API int xl_usb_device_status(const Device *device) { return device ? device->status : LIBUSB_ERROR_NO_MEM; }
API int xl_usb_claim(Device *device, int index) { return libusb_claim_interface(device->native, index); }
API int xl_usb_release(Device *device, int index) { return libusb_release_interface(device->native, index); }

API Transfer *xl_usb_read(Device *device, unsigned endpoint, int size, unsigned timeout)
{
    Transfer *transfer = calloc(1, sizeof(*transfer));
    if (!transfer) return NULL;
    transfer->data = malloc((size_t)size);
    if (!transfer->data) {
        transfer->status = LIBUSB_ERROR_NO_MEM;
    } else {
        transfer->status = libusb_bulk_transfer(device->native, (unsigned char)endpoint,
                                                transfer->data, size, &transfer->actual, timeout);
    }
    return transfer;
}

API Transfer *xl_usb_write(Device *device, unsigned endpoint, const char *data, size_t size, unsigned timeout)
{
    Transfer *transfer = calloc(1, sizeof(*transfer));
    if (!transfer) return NULL;
    if (size > INT32_MAX) {
        transfer->status = LIBUSB_ERROR_INVALID_PARAM;
    } else {
        transfer->status = libusb_bulk_transfer(device->native, (unsigned char)endpoint,
                                                (unsigned char *)data, (int)size,
                                                &transfer->actual, timeout);
    }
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
