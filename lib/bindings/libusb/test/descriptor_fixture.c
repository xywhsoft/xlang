#include <libusb.h>
#include <assert.h>
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API
#endif

struct libusb_context { int active; };
struct libusb_device { unsigned index, refs; };
struct libusb_device_handle { libusb_device *device; };

static libusb_context context;
static libusb_device devices[] = {{0, 0}, {1, 0}};
static unsigned configurations;

API int LIBUSB_CALL libusb_init_context(libusb_context **ctx, const struct libusb_init_option options[],
                                       int count)
{
    assert(!context.active && !options && !count);
    context.active = 1;
    *ctx = &context;
    return 0;
}

API void LIBUSB_CALL libusb_exit(libusb_context *ctx)
{
    assert(ctx == &context && context.active);
    assert(!devices[0].refs && !devices[1].refs && !configurations);
    context.active = 0;
}

API libusb_device * LIBUSB_CALL libusb_ref_device(libusb_device *device)
{
    assert(context.active);
    ++device->refs;
    return device;
}

API void LIBUSB_CALL libusb_unref_device(libusb_device *device)
{
    assert(context.active && device->refs);
    --device->refs;
}

API ssize_t LIBUSB_CALL libusb_get_device_list(libusb_context *ctx, libusb_device ***list)
{
    assert(ctx == &context && context.active);
    *list = calloc(3, sizeof(**list));
    if (!*list) return LIBUSB_ERROR_NO_MEM;
    (*list)[0] = libusb_ref_device(&devices[0]);
    (*list)[1] = libusb_ref_device(&devices[1]);
    return 2;
}

API void LIBUSB_CALL libusb_free_device_list(libusb_device **list, int unref)
{
    if (unref && list) {
        for (size_t i = 0; list[i]; ++i) libusb_unref_device(list[i]);
    }
    free(list);
}

API int LIBUSB_CALL libusb_get_device_descriptor(libusb_device *device, struct libusb_device_descriptor *dest)
{
    assert(context.active && device->refs);
    *dest = (struct libusb_device_descriptor){
        .bLength = 18, .bDescriptorType = LIBUSB_DT_DEVICE, .bcdUSB = 0x0200,
        .bDeviceClass = 0, .bDeviceSubClass = 3, .bDeviceProtocol = 9, .bMaxPacketSize0 = 64,
        .idVendor = 0x4567, .idProduct = 0x89ab, .bcdDevice = 0x0123,
        .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1
    };
    return 0;
}

API uint8_t LIBUSB_CALL libusb_get_bus_number(libusb_device *device) { (void)device; return 8; }
API uint8_t LIBUSB_CALL libusb_get_device_address(libusb_device *device) { return (uint8_t)(9 + device->index); }
API uint8_t LIBUSB_CALL libusb_get_port_number(libusb_device *device) { return device->index ? 4 : 0; }
API int LIBUSB_CALL libusb_get_device_speed(libusb_device *device)
{
    return device->index ? LIBUSB_SPEED_HIGH : LIBUSB_SPEED_FULL;
}

API int LIBUSB_CALL libusb_get_port_numbers(libusb_device *device, uint8_t *ports, int length)
{
    if (!device->index) return 0;
    if (length < 3) return LIBUSB_ERROR_OVERFLOW;
    ports[0] = 5;
    ports[1] = 2;
    ports[2] = 4;
    return 3;
}

typedef struct {
    struct libusb_config_descriptor config;
    struct libusb_interface interface;
    struct libusb_interface_descriptor settings[2];
    struct libusb_endpoint_descriptor endpoints[2];
    unsigned char config_extra[3], alternate_extra[2], endpoint_extra[2];
} FixtureConfig;

API int LIBUSB_CALL libusb_get_config_descriptor(libusb_device *device, uint8_t index,
                                                struct libusb_config_descriptor **out)
{
    assert(context.active && device->refs);
    if (index) return LIBUSB_ERROR_NOT_FOUND;
    FixtureConfig *fixture = calloc(1, sizeof(*fixture));
    if (!fixture) return LIBUSB_ERROR_NO_MEM;
    fixture->config_extra[0] = 3;
    fixture->config_extra[2] = 0xff;
    fixture->alternate_extra[0] = 0x21;
    fixture->endpoint_extra[1] = 0x31;
    fixture->config = (struct libusb_config_descriptor){
        .bLength = 9, .bDescriptorType = LIBUSB_DT_CONFIG, .wTotalLength = 48,
        .bNumInterfaces = 1, .bConfigurationValue = (uint8_t)(7 + device->index),
        .iConfiguration = 4, .bmAttributes = 0xa0, .MaxPower = 50,
        .interface = &fixture->interface, .extra = fixture->config_extra, .extra_length = 3
    };
    fixture->interface = (struct libusb_interface){fixture->settings, 2};
    fixture->settings[0] = (struct libusb_interface_descriptor){
        .bLength = 9, .bDescriptorType = LIBUSB_DT_INTERFACE, .bInterfaceNumber = 2,
        .bInterfaceClass = 0xff
    };
    fixture->settings[1] = (struct libusb_interface_descriptor){
        .bLength = 9, .bDescriptorType = LIBUSB_DT_INTERFACE, .bInterfaceNumber = 2,
        .bAlternateSetting = 3, .bNumEndpoints = 2, .bInterfaceClass = 0xff,
        .bInterfaceSubClass = 4, .bInterfaceProtocol = 5, .iInterface = 6,
        .endpoint = fixture->endpoints, .extra = fixture->alternate_extra, .extra_length = 2
    };
    fixture->endpoints[0] = (struct libusb_endpoint_descriptor){
        .bLength = 9, .bDescriptorType = LIBUSB_DT_ENDPOINT, .bEndpointAddress = 0x83,
        .bmAttributes = 1, .wMaxPacketSize = 0x0240, .bInterval = 2, .bRefresh = 7,
        .bSynchAddress = 4, .extra = fixture->endpoint_extra, .extra_length = 2
    };
    fixture->endpoints[1] = (struct libusb_endpoint_descriptor){
        .bLength = 7, .bDescriptorType = LIBUSB_DT_ENDPOINT, .bEndpointAddress = 0x04,
        .bmAttributes = 2, .wMaxPacketSize = 512
    };
    ++configurations;
    *out = &fixture->config;
    return 0;
}

API int LIBUSB_CALL libusb_get_active_config_descriptor(libusb_device *device,
                                                       struct libusb_config_descriptor **out)
{
    return device->index ? libusb_get_config_descriptor(device, 0, out) : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_get_config_descriptor_by_value(libusb_device *device, uint8_t value,
                                                         struct libusb_config_descriptor **out)
{
    return value == 7 + device->index ? libusb_get_config_descriptor(device, 0, out) : LIBUSB_ERROR_NOT_FOUND;
}

API void LIBUSB_CALL libusb_free_config_descriptor(struct libusb_config_descriptor *config)
{
    assert(config && configurations);
    --configurations;
    free(config);
}

API int LIBUSB_CALL libusb_open(libusb_device *device, libusb_device_handle **handle)
{
    assert(context.active && device->refs);
    if (!device->index) return LIBUSB_ERROR_ACCESS;
    *handle = malloc(sizeof(**handle));
    if (!*handle) return LIBUSB_ERROR_NO_MEM;
    (*handle)->device = libusb_ref_device(device);
    return 0;
}

API void LIBUSB_CALL libusb_close(libusb_device_handle *handle)
{
    libusb_unref_device(handle->device);
    free(handle);
}

API int LIBUSB_CALL libusb_claim_interface(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->index == 1 && handle->device->refs);
    return index == 2 ? 0 : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_release_interface(libusb_device_handle *handle, int index)
{
    return libusb_claim_interface(handle, index);
}

API int LIBUSB_CALL libusb_bulk_transfer(libusb_device_handle *handle, unsigned char endpoint,
                                        unsigned char *data, int length, int *actual, unsigned timeout)
{
    (void)handle;
    (void)endpoint;
    (void)data;
    (void)length;
    (void)timeout;
    *actual = 0;
    return LIBUSB_ERROR_NOT_SUPPORTED;
}

API const char * LIBUSB_CALL libusb_error_name(int status)
{
    return status == LIBUSB_ERROR_ACCESS ? "LIBUSB_ERROR_ACCESS" : "LIBUSB_FIXTURE_ERROR";
}
