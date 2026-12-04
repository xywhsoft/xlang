#include <stdlib.h>
#include <string.h>
#include "libusb_internal.h"
#include "../include/libusb_device_queries_abi.h"

int xl_usb_device_queries_init(Usb *context)
{
#if LIBUSB_API_VERSION >= 0x0100010C
#ifdef _WIN32
    InitializeSRWLock(&context->device_string_lock);
#else
    if (pthread_mutex_init(&context->device_string_lock, NULL)) return LIBUSB_ERROR_OTHER;
#endif
#else
    (void)context;
#endif
    return 0;
}

void xl_usb_device_queries_dispose(Usb *context)
{
#if LIBUSB_API_VERSION >= 0x0100010C && !defined(_WIN32)
    pthread_mutex_destroy(&context->device_string_lock);
#else
    (void)context;
#endif
}

XL_USB_API uint32_t xl_usb_native_api_version(void)
{
    return LIBUSB_API_VERSION;
}

XL_USB_API xstrview xl_usb_version_rc(const struct libusb_version *version)
{
    return (xstrview){version->rc, version->rc ? strlen(version->rc) : 0};
}

XL_USB_API xstrview xl_usb_version_description(const struct libusb_version *version)
{
    return (xstrview){version->describe, version->describe ? strlen(version->describe) : 0};
}

XL_USB_API XlUsbDeviceRef *xl_usb_device_reference(void *handle)
{
    Device *device = handle;
    XlUsbDeviceRef *reference = xl_usb_retain_device(device->owner, libusb_get_device(device->native));
    if (reference && device->wrapped) {
        atomic_fetch_add_explicit(&device->refs, 1, memory_order_relaxed);
        reference->wrapped_handle = device;
    }
    return reference;
}

XL_USB_API int xl_usb_ref_parent(XlUsbDeviceRef *reference, XlUsbDeviceRef **result)
{
    *result = NULL;
    Usb *context = reference->owner;
    libusb_device **devices = NULL;
    const ssize_t count = libusb_get_device_list(context->native, &devices);
    if (count < 0) return (int)count;

    // The borrowed parent is valid during enumeration. Resolve only the
    // original device instance, even if a new device reused its address.
    int status = LIBUSB_ERROR_NO_DEVICE;
    for (ssize_t i = 0; i < count; ++i) {
        if (devices[i] != reference->native) continue;
        libusb_device *parent = libusb_get_parent(reference->native);
        if (parent) *result = xl_usb_retain_device(context, parent);
        status = parent && !*result ? LIBUSB_ERROR_NO_MEM : 0;
        break;
    }
    libusb_free_device_list(devices, 1);
    return status;
}

XL_USB_API libusb_device *xl_usb_ref_native(XlUsbDeviceRef *reference)
{
    return reference->native;
}

XL_USB_API int xl_usb_ref_port_numbers(XlUsbDeviceRef *reference, int capacity, void **data, size_t *size)
{
    *data = NULL;
    *size = 0;
    if (capacity <= 0) return LIBUSB_ERROR_INVALID_PARAM;
    uint8_t local[7];
    uint8_t *ports = capacity <= (int)sizeof(local) ? local : malloc((size_t)capacity);
    if (!ports) return LIBUSB_ERROR_NO_MEM;
    int count = libusb_get_port_numbers(reference->native, ports, capacity);
    if (count <= 0) {
        if (ports != local) free(ports);
        return count;
    }
    if (ports != local) {
        *data = ports;
    } else {
        *data = malloc((size_t)count);
        if (!*data) return LIBUSB_ERROR_NO_MEM;
        memcpy(*data, local, (size_t)count);
    }
    *size = (size_t)count;
    return count;
}

XL_USB_API void xl_usb_ref_ports(XlUsbDeviceRef *reference, void **data, size_t *size, int *status)
{
    const int count = xl_usb_ref_port_numbers(reference, 7, data, size);
    *status = count < 0 ? count : 0;
}

XL_USB_API int xl_usb_ref_session_data(XlUsbDeviceRef *reference, unsigned long *identity)
{
#if LIBUSB_API_VERSION >= 0x0100010C
    *identity = libusb_get_session_data(reference->native);
    return 0;
#else
    (void)reference;
    *identity = 0;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#endif
}

#if LIBUSB_API_VERSION >= 0x0100010C
static int read_cached_string(XlUsbDeviceRef *reference, int kind, char *text, int capacity)
{
    // The pinned upstream implementation populates its per-device cache
    // without synchronizing simultaneous first reads through aliases.
    Usb *context = reference->owner;
#ifdef _WIN32
    AcquireSRWLockExclusive(&context->device_string_lock);
#else
    pthread_mutex_lock(&context->device_string_lock);
#endif
    int status = libusb_get_device_string(reference->native, (enum libusb_device_string_type)kind, text, capacity);
#ifdef _WIN32
    ReleaseSRWLockExclusive(&context->device_string_lock);
#else
    pthread_mutex_unlock(&context->device_string_lock);
#endif
    return status;
}
#endif

XL_USB_API int xl_usb_ref_device_string(XlUsbDeviceRef *reference, int kind, int capacity, void **text, size_t *size)
{
    *text = NULL;
    *size = 0;
#if LIBUSB_API_VERSION >= 0x0100010C
    if (capacity < 0 || kind < 0 || kind >= LIBUSB_DEVICE_STRING_COUNT) return LIBUSB_ERROR_INVALID_PARAM;
    // Upstream requires a positive argument even when the buffer is NULL.
    if (!capacity) return read_cached_string(reference, kind, NULL, 1);
    if ((unsigned)capacity > LIBUSB_DEVICE_STRING_BYTES_MAX) capacity = LIBUSB_DEVICE_STRING_BYTES_MAX;
    char *result = malloc((size_t)capacity);
    if (!result) return LIBUSB_ERROR_NO_MEM;
    const int required = read_cached_string(reference, kind, result, capacity);
    if (required <= 0) {
        free(result);
        return required < 0 ? required : LIBUSB_ERROR_IO;
    }
    const char *end = required <= capacity && result[required - 1] == '\0' ? result + required - 1 :
        memchr(result, '\0', (size_t)capacity);
    if (!end) {
        free(result);
        return LIBUSB_ERROR_IO;
    }
    *text = result;
    *size = (size_t)(end - result);
    return required;
#else
    (void)reference;
    (void)kind;
    (void)capacity;
    return LIBUSB_ERROR_NOT_SUPPORTED;
#endif
}

XL_USB_API int xl_usb_open_first_prepared(void *handle, void *owner, uint16_t vid, uint16_t pid)
{
    Device *device = handle;
    Usb *context = owner;
    xl_usb_retain_context(context);
    device->native = libusb_open_device_with_vid_pid(context->native, vid, pid);
    if (!device->native) {
        xl_usb_dispose(context);
        return 0;
    }
    device->owner = context;
    return 1;
}
