#include <libusb.h>
#include <assert.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "storage_fixture.h"

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#include <dlfcn.h>
#define API
#endif

struct libusb_context {
    int active;
    int log_level;
    libusb_log_cb log;
};
struct libusb_device { unsigned index, refs; };
struct libusb_device_handle {
    libusb_device *device;
    int configuration;
    int wrapped;
    int kernel_driver;
    int auto_detach;
    int streams;
    int stream_free_failure;
    unsigned char *dma;
    size_t dma_size;
    int dma_free_failure;
    int raw_io;
};

static libusb_context context;
static unsigned default_users;
static libusb_device devices[] = {{0, 0}, {1, 0}};
static libusb_device replacement = {1, 0};
static libusb_device wrapped_device = {1, 0};
static unsigned wrapped_handles;
static libusb_device *visible_child;
static unsigned device_lists;
static int next_scan_fails;
static unsigned configurations;
static unsigned bos_descriptors;
static unsigned iad_arrays;
static unsigned allocated_transfers;
static unsigned freed_transfer_buffers;
static unsigned queued;
static int interrupted;
static int rejected_submission;
static int event_lock;
static int waiters_lock;
static int seen_event_method;
static int64_t seen_event_seconds;
static int64_t seen_event_microseconds;
static int waiter_calls;
static int waiter_wake_countdown;
static libusb_pollfd_added_cb poll_added;
static libusb_pollfd_removed_cb poll_removed;
static void *poll_userdata;
static unsigned hotplug_iteration;
static int default_log_level;
static libusb_log_cb global_log;
#ifdef XL_USB_FIXTURE_UCRT
static HMODULE fixture_heap;
#endif

typedef struct {
    libusb_hotplug_callback_fn callback;
    void *userdata;
    int events;
    int removed;
    int matches;
} Hotplug;

static Hotplug hotplug[8];
static unsigned next_hotplug;

enum {
    EVENT_TIMED = 1, EVENT_BLOCKING, EVENT_LOCKED, EVENT_WAITERS,
    EVENT_COMPLETION_TIMED, EVENT_COMPLETION_BLOCKING
};

static void record_event_wait(int method, const struct timeval *timeout)
{
    seen_event_method = method;
    seen_event_seconds = timeout ? timeout->tv_sec : -1;
    seen_event_microseconds = timeout ? timeout->tv_usec : 0;
}

API int xl_usb_fixture_event_method(void) { return seen_event_method; }
API int64_t xl_usb_fixture_event_seconds(void) { return seen_event_seconds; }
API int64_t xl_usb_fixture_event_microseconds(void) { return seen_event_microseconds; }
API int xl_usb_fixture_waiter_calls(void) { return waiter_calls; }
API void xl_usb_fixture_wake_waiter_on(int count) { waiter_wake_countdown = count; }

API int xl_usb_fixture_has_windows_waiters(void)
{
#ifdef _WIN32
    return 1;
#else
    return 0;
#endif
}

typedef struct {
    struct libusb_transfer *transfer;
    int cancelled;
} Pending;

static Pending pending[8];

static void emit_log(libusb_context *ctx, enum libusb_log_level level, const char *message)
{
    if ((int)level > ctx->log_level) return;
    if (global_log) global_log(NULL, level, message);
    if (ctx->log) ctx->log(ctx, level, message);
}

static libusb_context *resolve_context(libusb_context *ctx)
{
    assert(ctx || default_users);
    return ctx ? ctx : &context;
}

API void xl_usb_fixture_log(void)
{
    assert(context.active);
    emit_log(&context, LIBUSB_LOG_LEVEL_WARNING, "fixture worker log");
}

API int LIBUSB_CALL libusb_init_context(libusb_context **ctx, const struct libusb_init_option options[],
                                       int count)
{
    if (!ctx && default_users) {
        ++default_users;
        return 0;
    }
    assert(!context.active && count >= 1 && options);
    context.log = NULL;
    context.log_level = default_log_level;
    for (int i = 0; i < count; ++i) {
        switch (options[i].option) {
        case LIBUSB_OPTION_LOG_CB:
            assert(options[i].value.log_cbval);
            context.log = options[i].value.log_cbval;
            break;
        case LIBUSB_OPTION_LOG_LEVEL:
            context.log_level = options[i].value.ival;
            if (context.log_level < LIBUSB_LOG_LEVEL_NONE ||
                context.log_level > LIBUSB_LOG_LEVEL_DEBUG)
                return LIBUSB_ERROR_INVALID_PARAM;
            break;
        case LIBUSB_OPTION_NO_DEVICE_DISCOVERY:
            assert(i == 2 && count == 4 && options[i].value.ival == 0);
            assert(options[i - 1].option == LIBUSB_OPTION_LOG_LEVEL);
            assert(options[i - 1].value.ival == LIBUSB_LOG_LEVEL_WARNING);
            assert(options[i + 1].option == LIBUSB_OPTION_LOG_LEVEL);
            break;
        case LIBUSB_OPTION_USE_USBDK:
            emit_log(&context, LIBUSB_LOG_LEVEL_WARNING, "fixture init failed");
            return LIBUSB_ERROR_NOT_FOUND;
        default:
            assert(0);
        }
    }
    assert(context.log);
    storage_init();
    context.active = 1;
    visible_child = &devices[1];
    next_scan_fails = 0;
    interrupted = 0;
    rejected_submission = 0;
    freed_transfer_buffers = 0;
    event_lock = 0;
    waiters_lock = 0;
    waiter_calls = 0;
    waiter_wake_countdown = 0;
    poll_added = NULL;
    poll_removed = NULL;
    poll_userdata = NULL;
    hotplug_iteration = 0;
    next_hotplug = 0;
    memset(hotplug, 0, sizeof(hotplug));
    emit_log(&context, LIBUSB_LOG_LEVEL_WARNING, "fixture init");
    if (ctx) *ctx = &context;
    else default_users = 1;
    return 0;
}

API void LIBUSB_CALL libusb_exit(libusb_context *ctx)
{
    if (!ctx) {
        assert(default_users);
        if (--default_users) return;
        ctx = &context;
    }
    assert(ctx == &context && context.active);
    assert(!devices[0].refs && !devices[1].refs && !replacement.refs && !device_lists && !configurations);
    assert(!wrapped_handles && !wrapped_device.refs);
    assert(!bos_descriptors && !iad_arrays);
    assert(!allocated_transfers && !queued);
    assert(!event_lock && !waiters_lock);
    if (poll_removed) {
        poll_removed(4, poll_userdata);
        poll_removed(17, poll_userdata);
    }
    for (unsigned i = 0; i < next_hotplug; ++i) assert(!hotplug[i].callback || hotplug[i].removed);
    emit_log(&context, LIBUSB_LOG_LEVEL_WARNING, "fixture exit");
#ifdef XL_USB_FIXTURE_UCRT
    if (fixture_heap) FreeLibrary(fixture_heap);
    fixture_heap = NULL;
#endif
    storage_exit();
    context.active = 0;
    context.log = NULL;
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
    ctx = resolve_context(ctx);
    emit_log(ctx, LIBUSB_LOG_LEVEL_WARNING, "fixture devices");
    assert(ctx == &context && context.active);
    if (next_scan_fails) {
        next_scan_fails = 0;
        return LIBUSB_ERROR_IO;
    }
    *list = calloc(3, sizeof(**list));
    if (!*list) return LIBUSB_ERROR_NO_MEM;
    ++device_lists;
    (*list)[0] = libusb_ref_device(&devices[0]);
    (*list)[1] = libusb_ref_device(visible_child);
    return 2;
}

API void LIBUSB_CALL libusb_free_device_list(libusb_device **list, int unref)
{
    if (unref && list) {
        for (size_t i = 0; list[i]; ++i) libusb_unref_device(list[i]);
    }
    if (list) {
        assert(device_lists);
        --device_lists;
    }
    free(list);
}

API void xl_usb_fixture_replace_child(void)
{
    assert(context.active);
    visible_child = &replacement;
}

API void xl_usb_fixture_fail_next_scan(void)
{
    assert(context.active);
    next_scan_fails = 1;
}

API libusb_device * LIBUSB_CALL libusb_get_parent(libusb_device *device)
{
    assert(context.active && device_lists && device->refs);
    assert(device == &devices[0] || device == visible_child);
    return device->index ? &devices[0] : NULL;
}

API const struct libusb_version * LIBUSB_CALL libusb_get_version(void)
{
#if LIBUSB_API_VERSION >= 0x0100010C
    static const struct libusb_version version = {1, 0, 30, 77, "-rc-fixture", NULL};
#else
    static const struct libusb_version version = {1, 0, 29, 77, "-rc-fixture", NULL};
#endif
    return &version;
}

API int LIBUSB_CALL libusb_get_device_descriptor(libusb_device *device, struct libusb_device_descriptor *dest)
{
    assert(context.active && device->refs);
    *dest = (struct libusb_device_descriptor){
        .bLength = 18, .bDescriptorType = LIBUSB_DT_DEVICE, .bcdUSB = 0x0200,
        .bDeviceClass = 0, .bDeviceSubClass = 3, .bDeviceProtocol = 9, .bMaxPacketSize0 = 64,
        .idVendor = 0x4567, .idProduct = device == &replacement ? 0x89ac : 0x89ab, .bcdDevice = 0x0123,
        .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1
    };
    if (storage.phase && device->index) {
        dest->idVendor = storage_is("vendor") ? 0x4567 : 0x46f4;
        dest->idProduct = 1;
    }
    return 0;
}

API uint8_t LIBUSB_CALL libusb_get_bus_number(libusb_device *device) { (void)device; return 8; }
API uint8_t LIBUSB_CALL libusb_get_device_address(libusb_device *device)
{
    return storage.phase && device->index ? 254 : (uint8_t)(9 + device->index);
}
API uint8_t LIBUSB_CALL libusb_get_port_number(libusb_device *device) { return device->index ? 4 : 0; }
API int LIBUSB_CALL libusb_get_device_speed(libusb_device *device)
{
    return device->index ? LIBUSB_SPEED_HIGH : LIBUSB_SPEED_FULL;
}

API int LIBUSB_CALL libusb_get_port_numbers(libusb_device *device, uint8_t *ports, int length)
{
    assert(context.active && device->refs);
    if (length <= 0) return LIBUSB_ERROR_INVALID_PARAM;
    if (!device->index) return 0;
    if (length < 3) return LIBUSB_ERROR_OVERFLOW;
    ports[0] = 5;
    ports[1] = 2;
    ports[2] = 4;
    return 3;
}

API int LIBUSB_CALL libusb_get_max_packet_size(libusb_device *device, unsigned char endpoint)
{
    assert(context.active && device->refs);
    if (endpoint == 0x04) return 512;
    if (endpoint != 0x83) return LIBUSB_ERROR_NOT_FOUND;
    return device == &replacement ? 0x1240 : 0x0240;
}

API int LIBUSB_CALL libusb_get_max_iso_packet_size(libusb_device *device, unsigned char endpoint)
{
    if (device == &replacement && endpoint == 0x83) return 1728;
    return libusb_get_max_packet_size(device, endpoint);
}

API int LIBUSB_CALL libusb_get_max_alt_packet_size(libusb_device *device, int interface_number,
                                                  int alternate, unsigned char endpoint)
{
    if (interface_number != 2 || alternate != 3) return LIBUSB_ERROR_NOT_FOUND;
    return libusb_get_max_iso_packet_size(device, endpoint);
}

#if LIBUSB_API_VERSION >= 0x0100010C
API unsigned long LIBUSB_CALL libusb_get_session_data(libusb_device *device)
{
    assert(context.active && device->refs);
    return device->index ? (device == &replacement ? 0xf0000002UL : 0xf0000001UL) : 0;
}

API int LIBUSB_CALL libusb_get_device_string(libusb_device *device, enum libusb_device_string_type kind,
                                            char *output, int capacity)
{
    static const char manufacturer[] = "A\xe4\xb8\xad\xf0\x9f\x99\x82Z";
    static atomic_int reading;
    assert(context.active && device->refs && capacity >= 1 && (unsigned)capacity <= LIBUSB_DEVICE_STRING_BYTES_MAX);
    assert(!atomic_exchange_explicit(&reading, 1, memory_order_relaxed));
#ifdef _WIN32
    if (getenv("XLANG_LIBUSB_FIXTURE_STRING_DELAY")) Sleep(3);
#endif
    int result = sizeof(manufacturer);
    if (kind == LIBUSB_DEVICE_STRING_SERIAL_NUMBER) {
        result = LIBUSB_ERROR_NOT_FOUND;
    } else if (kind == LIBUSB_DEVICE_STRING_PRODUCT) {
        if (output) output[0] = 0;
        result = 1;
    } else {
        assert(kind == LIBUSB_DEVICE_STRING_MANUFACTURER);
        if (output) {
            size_t length = 0;
            if (capacity >= 2) length = 1;
            if (capacity >= 5) length = 4;
            if (capacity >= 9) length = 8;
            if (capacity >= 10) length = 9;
            memcpy(output, manufacturer, length);
            output[length] = 0;
        }
    }
    atomic_store_explicit(&reading, 0, memory_order_relaxed);
    return result;
}
#endif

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
        .bmAttributes = 1, .wMaxPacketSize = device == &replacement ? 0x1240 : 0x0240, .bInterval = 2, .bRefresh = 7,
        .bSynchAddress = 4, .extra = fixture->endpoint_extra, .extra_length = 2
    };
    fixture->endpoints[1] = (struct libusb_endpoint_descriptor){
        .bLength = 7, .bDescriptorType = LIBUSB_DT_ENDPOINT, .bEndpointAddress = 0x04,
        .bmAttributes = 2, .wMaxPacketSize = 512
    };
    if (storage.phase) {
        fixture->interface.num_altsetting = 1;
        fixture->settings[0].bInterfaceClass = 8;
        fixture->settings[0].bInterfaceSubClass = 6;
        fixture->settings[0].bInterfaceProtocol = storage_is("protocol") ? 0 : 80;
        fixture->settings[0].bNumEndpoints = 2;
        fixture->settings[0].endpoint = fixture->endpoints;
        fixture->endpoints[0].bmAttributes = storage_is("endpoint") ? 3 : 2;
        fixture->endpoints[0].wMaxPacketSize = 512;
    }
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

static const uint8_t fixture_capabilities[][23] = {
    {7, 16, 2, 2, 0, 0, 0xa0},
    {10, 16, 3, 2, 0x0f, 0, 1, 42, 0x34, 0x12},
    {20, 16, 10, 0, 0x11, 0, 0, 0, 3, 0x32, 0, 0, 0x33, 0x40, 5, 0, 0xf4, 0x40, 10, 0},
    {20, 16, 4, 0x33, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 255},
    {23, 16, 5, 0x77, 255, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0, 0x81, 0, 0xff},
    {5, 16, 0x7f, 0, 0xa5},
    {3, 16, 1},
};

API void LIBUSB_CALL libusb_free_bos_descriptor(struct libusb_bos_descriptor *bos)
{
    if (!bos) return;
    assert(bos_descriptors);
    for (unsigned i = 0; i < bos->bNumDeviceCaps; ++i) free(bos->dev_capability[i]);
    --bos_descriptors;
    free(bos);
}

API int LIBUSB_CALL libusb_get_bos_descriptor(libusb_device_handle *handle, struct libusb_bos_descriptor **out)
{
    assert(context.active && handle->device->index == 1 && handle->device->refs);
    if (!handle->configuration) return LIBUSB_ERROR_NO_MEM;
    if (queued) {
        struct timeval timeout = {0};
        int status = libusb_handle_events_timeout(&context, &timeout);
        if (status) return status;
    }
    const unsigned count = sizeof(fixture_capabilities) / sizeof(fixture_capabilities[0]);
    struct libusb_bos_descriptor *bos = calloc(1, sizeof(*bos) + count * sizeof(bos->dev_capability[0]));
    if (!bos) return LIBUSB_ERROR_NO_MEM;
    ++bos_descriptors;
    bos->bLength = 5;
    bos->bDescriptorType = LIBUSB_DT_BOS;
    bos->wTotalLength = 5;
    for (unsigned i = 0; i < count; ++i) {
        size_t length = fixture_capabilities[i][0];
        bos->dev_capability[i] = malloc(length);
        if (!bos->dev_capability[i]) {
            libusb_free_bos_descriptor(bos);
            return LIBUSB_ERROR_NO_MEM;
        }
        memcpy(bos->dev_capability[i], fixture_capabilities[i], length);
        ++bos->bNumDeviceCaps;
        bos->wTotalLength += (uint16_t)length;
    }
    *out = bos;
    return 0;
}

API int LIBUSB_CALL libusb_get_interface_association_descriptors(libusb_device *device, uint8_t index,
    struct libusb_interface_association_descriptor_array **out)
{
    static const struct libusb_interface_association_descriptor associations[] = {
        {8, LIBUSB_DT_INTERFACE_ASSOCIATION, 2, 3, 0xef, 2, 1, 17},
        {8, LIBUSB_DT_INTERFACE_ASSOCIATION, 8, 2, 0xff, 9, 0, 0},
    };
    assert(context.active && device->refs);
    if (index == 2) return LIBUSB_ERROR_NO_MEM;
    if (index) return LIBUSB_ERROR_NOT_FOUND;
    struct libusb_interface_association_descriptor_array *result = calloc(1, sizeof(*result));
    if (!result) return LIBUSB_ERROR_NO_MEM;
    if (device->index) {
        result->length = sizeof(associations) / sizeof(associations[0]);
        result->iad = associations;
    }
    ++iad_arrays;
    *out = result;
    return 0;
}

API int LIBUSB_CALL libusb_get_active_interface_association_descriptors(libusb_device *device,
    struct libusb_interface_association_descriptor_array **out)
{
    return libusb_get_interface_association_descriptors(device, 0, out);
}

API void LIBUSB_CALL libusb_free_interface_association_descriptors(
    struct libusb_interface_association_descriptor_array *array)
{
    if (!array) return;
    assert(iad_arrays);
    --iad_arrays;
    free(array);
}

// Use the candidate's real vendor parser for wire bytes. The fixture supplies
// only the device and deterministic descriptors, including allocation failures.
#ifdef _WIN32
static FARPROC real_decoder(const char *name)
{
    static HMODULE module;
    if (!module) {
        const wchar_t *path = _wgetenv(L"XLANG_LIBUSB_FIXTURE_UPSTREAM");
        assert(path);
        module = LoadLibraryW(path);
    }
    assert(module);
    return GetProcAddress(module, name);
}
typedef FARPROC FixtureSymbol;
#else
static void *real_decoder(const char *name)
{
    static void *module;
    if (!module) {
        const char *path = getenv("XLANG_LIBUSB_FIXTURE_UPSTREAM");
        assert(path);
        module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    }
    assert(module);
    return dlsym(module, name);
}
typedef void *FixtureSymbol;
#endif

#define REAL_PARSER(NAME, INPUT, OUTPUT) \
    API int LIBUSB_CALL NAME(libusb_context *ctx, INPUT *input, struct OUTPUT **out) \
    { \
        int (LIBUSB_CALL *delegate)(libusb_context *, INPUT *, struct OUTPUT **); \
        FixtureSymbol symbol = real_decoder(#NAME); \
        assert(symbol && !ctx); \
        _Static_assert(sizeof(delegate) == sizeof(symbol), "native function pointer size"); \
        memcpy(&delegate, &symbol, sizeof(delegate)); \
        return delegate(ctx, input, out); \
    }

#define REAL_FREE(NAME, TYPE) \
    API void LIBUSB_CALL NAME(struct TYPE *value) \
    { \
        void (LIBUSB_CALL *delegate)(struct TYPE *); \
        FixtureSymbol symbol = real_decoder(#NAME); \
        assert(symbol); \
        _Static_assert(sizeof(delegate) == sizeof(symbol), "native function pointer size"); \
        memcpy(&delegate, &symbol, sizeof(delegate)); \
        delegate(value); \
    }

REAL_PARSER(libusb_get_usb_2_0_extension_descriptor, struct libusb_bos_dev_capability_descriptor,
            libusb_usb_2_0_extension_descriptor)
REAL_PARSER(libusb_get_ss_usb_device_capability_descriptor, struct libusb_bos_dev_capability_descriptor,
            libusb_ss_usb_device_capability_descriptor)
REAL_PARSER(libusb_get_ssplus_usb_device_capability_descriptor, struct libusb_bos_dev_capability_descriptor,
            libusb_ssplus_usb_device_capability_descriptor)
REAL_PARSER(libusb_get_container_id_descriptor, struct libusb_bos_dev_capability_descriptor,
            libusb_container_id_descriptor)
REAL_PARSER(libusb_get_platform_descriptor, struct libusb_bos_dev_capability_descriptor,
            libusb_platform_descriptor)
REAL_PARSER(libusb_get_ss_endpoint_companion_descriptor, const struct libusb_endpoint_descriptor,
            libusb_ss_endpoint_companion_descriptor)
REAL_FREE(libusb_free_usb_2_0_extension_descriptor, libusb_usb_2_0_extension_descriptor)
REAL_FREE(libusb_free_ss_usb_device_capability_descriptor, libusb_ss_usb_device_capability_descriptor)
REAL_FREE(libusb_free_ssplus_usb_device_capability_descriptor, libusb_ssplus_usb_device_capability_descriptor)
REAL_FREE(libusb_free_container_id_descriptor, libusb_container_id_descriptor)
REAL_FREE(libusb_free_platform_descriptor, libusb_platform_descriptor)
REAL_FREE(libusb_free_ss_endpoint_companion_descriptor, libusb_ss_endpoint_companion_descriptor)

#undef REAL_PARSER
#undef REAL_FREE

API int LIBUSB_CALL libusb_setlocale(const char *locale)
{
    int (LIBUSB_CALL *delegate)(const char *);
    FixtureSymbol symbol = real_decoder("libusb_setlocale");
    assert(symbol && sizeof(delegate) == sizeof(symbol));
    memcpy(&delegate, &symbol, sizeof(delegate));
    return delegate(locale);
}

API const char * LIBUSB_CALL libusb_strerror(int code)
{
    const char * (LIBUSB_CALL *delegate)(int);
    FixtureSymbol symbol = real_decoder("libusb_strerror");
    assert(symbol && sizeof(delegate) == sizeof(symbol));
    memcpy(&delegate, &symbol, sizeof(delegate));
    return delegate(code);
}

API int LIBUSB_CALLV libusb_set_option(libusb_context *ctx, enum libusb_option option, ...)
{
    assert(!ctx || (ctx == &context && context.active));
    if (option == LIBUSB_OPTION_LOG_LEVEL) {
        va_list args;
        va_start(args, option);
        const int level = va_arg(args, int);
        va_end(args);
        if (level < LIBUSB_LOG_LEVEL_NONE || level > LIBUSB_LOG_LEVEL_DEBUG)
            return LIBUSB_ERROR_INVALID_PARAM;
        if (ctx) ctx->log_level = level;
        else {
            default_log_level = level;
            if (context.active) context.log_level = level;
        }
        return LIBUSB_SUCCESS;
    }
    if (option == LIBUSB_OPTION_NO_DEVICE_DISCOVERY) return LIBUSB_SUCCESS;
    if (option == LIBUSB_OPTION_USE_USBDK) return LIBUSB_ERROR_NOT_FOUND;
    return LIBUSB_ERROR_INVALID_PARAM;
}

API void LIBUSB_CALL libusb_set_log_cb(libusb_context *ctx, libusb_log_cb callback, int mode)
{
    if (mode == LIBUSB_LOG_CB_GLOBAL) {
        assert(!ctx && (!!callback != !!global_log));
        global_log = callback;
    } else {
        assert(mode == LIBUSB_LOG_CB_CONTEXT && !ctx && default_users && context.active);
        context.log = callback;
    }
}

static int open_handle(libusb_device *device, libusb_device_handle **handle, int wrapped)
{
    assert(context.active);
    assert(wrapped ? device == &wrapped_device && !device->refs : device->refs > 0);
    if (!device->index) return LIBUSB_ERROR_ACCESS;
    *handle = calloc(1, sizeof(**handle));
    if (!*handle) return LIBUSB_ERROR_NO_MEM;
    (*handle)->device = libusb_ref_device(device);
    (*handle)->configuration = 8;
    if (storage_is("bound")) (*handle)->kernel_driver = 1;
    (*handle)->wrapped = wrapped;
    wrapped_handles += (unsigned)wrapped;
    if (poll_added) poll_added(31, 5, poll_userdata);
    return 0;
}

API int LIBUSB_CALL libusb_open(libusb_device *device, libusb_device_handle **handle)
{
    assert(device != &wrapped_device);
    return open_handle(device, handle, 0);
}

API int LIBUSB_CALL libusb_wrap_sys_device(libusb_context *ctx, intptr_t system_handle,
                                          libusb_device_handle **handle)
{
    assert(ctx == &context && context.active);
    if (system_handle == -1) return LIBUSB_ERROR_ACCESS;
    if (system_handle == -2) return LIBUSB_ERROR_NO_MEM;
#ifdef _WIN32
    assert(system_handle == INT64_C(4294967333));
#else
    assert(system_handle == 37);
#endif
    assert(!wrapped_handles);
    return open_handle(&wrapped_device, handle, 1);
}

API void LIBUSB_CALL libusb_close(libusb_device_handle *handle)
{
    assert(!handle->streams && !handle->dma && !storage.claimed);
    if (poll_removed) poll_removed(31, poll_userdata);
    if (handle->wrapped) {
        assert(wrapped_handles == 1 && wrapped_device.refs == 1 && !queued);
        --wrapped_handles;
    }
    libusb_unref_device(handle->device);
    free(handle);
}

API libusb_device * LIBUSB_CALL libusb_get_device(libusb_device_handle *handle)
{
    assert(context.active && handle->device->refs);
    return handle->device;
}

API libusb_device_handle * LIBUSB_CALL libusb_open_device_with_vid_pid(libusb_context *ctx,
                                                                    uint16_t vid, uint16_t pid)
{
    libusb_device **list = NULL;
    if (libusb_get_device_list(ctx, &list) < 0) return NULL;
    libusb_device_handle *handle = NULL;
    for (size_t i = 0; list[i]; ++i) {
        struct libusb_device_descriptor descriptor;
        if (libusb_get_device_descriptor(list[i], &descriptor)) break;
        if (descriptor.idVendor == vid && descriptor.idProduct == pid) {
            libusb_open(list[i], &handle);
            break;
        }
    }
    libusb_free_device_list(list, 1);
    return handle;
}

API int LIBUSB_CALL libusb_claim_interface(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->index == 1 && handle->device->refs);
    if (index != 2) return LIBUSB_ERROR_NOT_FOUND;
    if (handle->kernel_driver && !handle->auto_detach) return LIBUSB_ERROR_BUSY;
    if (storage.phase) {
        assert(!storage.claimed && !strcmp(storage.phase, "serial"));
        storage.claimed = true;
        storage.phase = "claim";
    }
    if (handle->auto_detach) handle->kernel_driver = 0;
    return 0;
}

API int LIBUSB_CALL libusb_release_interface(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->refs);
    if (storage.phase) {
        assert(storage.claimed && index == 2 && !queued && !allocated_transfers);
        storage.claimed = false;
    }
    return index == 2 ? 0 : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_get_configuration(libusb_device_handle *handle, int *value)
{
    assert(context.active && handle->device->refs);
    *value = handle->configuration;
    return 0;
}

API int LIBUSB_CALL libusb_set_configuration(libusb_device_handle *handle, int value)
{
    assert(context.active && handle->device->refs);
    if (value != -1 && value != 0 && value != 8) return LIBUSB_ERROR_NOT_FOUND;
    handle->configuration = value < 0 ? 0 : value;
    return 0;
}

API int LIBUSB_CALL libusb_set_interface_alt_setting(libusb_device_handle *handle, int index, int setting)
{
    assert(context.active && handle->device->refs);
    return index == 2 && setting == 3 ? 0 : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_clear_halt(libusb_device_handle *handle, unsigned char endpoint)
{
    assert(context.active && handle->device->refs);
    return endpoint == 0x83 ? 0 : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_reset_device(libusb_device_handle *handle)
{
    assert(context.active && handle->device->refs);
    return handle->configuration == 8 ? 0 : LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_kernel_driver_active(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->refs);
    return index == 2 ? handle->kernel_driver : LIBUSB_ERROR_NOT_SUPPORTED;
}

API int LIBUSB_CALL libusb_attach_kernel_driver(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->refs);
    if (index != 2) return LIBUSB_ERROR_NOT_SUPPORTED;
    handle->kernel_driver = 1;
    return 0;
}

API int LIBUSB_CALL libusb_detach_kernel_driver(libusb_device_handle *handle, int index)
{
    assert(context.active && handle->device->refs);
    if (index != 2) return LIBUSB_ERROR_NOT_SUPPORTED;
    if (!handle->kernel_driver) return LIBUSB_ERROR_NOT_FOUND;
    handle->kernel_driver = 0;
    return 0;
}

API int LIBUSB_CALL libusb_set_auto_detach_kernel_driver(libusb_device_handle *handle, int enabled)
{
    assert(context.active && handle->device->refs && (enabled == 0 || enabled == 1));
    handle->auto_detach = enabled;
    return 0;
}

API int LIBUSB_CALL libusb_bulk_transfer(libusb_device_handle *handle, unsigned char endpoint,
                                        unsigned char *data, int length, int *actual, unsigned timeout)
{
    *actual = 0;
    assert(context.active && handle->device->refs && (data || length == 0));
    if (storage.phase) return storage_bulk(endpoint, data, length, actual, timeout);
    if ((endpoint == 0x83 || endpoint == 4) && length == 0 && timeout == 0) return 0;
    if (endpoint == 0x83 && length == 8 && timeout == 21) {
        memcpy(data, "B\0", 2);
        *actual = 2;
        return LIBUSB_ERROR_TIMEOUT;
    }
    return LIBUSB_ERROR_PIPE;
}

API int LIBUSB_CALL libusb_interrupt_transfer(libusb_device_handle *handle, unsigned char endpoint,
                                             unsigned char *data, int length, int *actual, unsigned timeout)
{
    assert(context.active && handle->device->refs && data);
    *actual = 0;
    if (endpoint == 0x83 && length == 8) {
        if (timeout == 17) {
            memcpy(data, "I\0", 2);
            *actual = 2;
            return LIBUSB_ERROR_TIMEOUT;
        }
        if (timeout == 0) {
            memcpy(data, "I\0\xff", 3);
            *actual = 3;
            return 0;
        }
    }
    if (endpoint == 4 && length == 3 && timeout == UINT32_MAX && !memcmp(data, "O\0P", 3)) {
        *actual = 1;
        return LIBUSB_ERROR_TIMEOUT;
    }
    return LIBUSB_ERROR_PIPE;
}

API int LIBUSB_CALL libusb_control_transfer(libusb_device_handle *handle, uint8_t type, uint8_t request,
                                           uint16_t value, uint16_t index, unsigned char *data,
                                           uint16_t size, unsigned int timeout)
{
    assert(context.active && handle->device->refs && data);
    if (value == UINT16_MAX && index == 0x8001 && request == 77) {
        if (type == 0xc1 && size == 8 && timeout == 0) {
            memcpy(data, "C\0\xff", 3);
            return 3;
        }
        if (type == 0x41 && size == 3 && timeout == UINT32_MAX && !memcmp(data, "R\0Q", 3))
            return 2;
        if (type == 0x41 && size == 0 && timeout == 0) return 0;
        if (type == 0xc1 && size == 8 && timeout == 17) {
            memcpy(data, "T\0", 2);
            return LIBUSB_ERROR_TIMEOUT;
        }
    }
    if (type == LIBUSB_ENDPOINT_IN && request == LIBUSB_REQUEST_GET_DESCRIPTOR && timeout == 1000) {
        if (value == 0x0100 && index == 0 && size >= 4) {
            memcpy(data, "\x12\x01\0\x02", 4);
            return 4;
        }
        if (value == 0x0300 && index == 0 && size >= 4) {
            memcpy(data, "\x04\x03\x09\x04", 4);
            return 4;
        }
        if (value == 0x0303 && index == 0x0409 && size >= 4) {
            if (storage.phase) return storage_serial(data, size);
            memcpy(data, "\x04\x03\x00\xd8", 4);
            return 4;
        }
        if (value == 0x0304 && index == 0x0409 && size >= 2) {
            memcpy(data, "\x02\x03", 2);
            return 2;
        }
        if (value == 0x0302 && index == 0x0409 && size >= 6) {
            memcpy(data, "\x06\x03" "A\0B\0", 6);
            return 6;
        }
    }
    return LIBUSB_ERROR_PIPE;
}

API int LIBUSB_CALL libusb_get_string_descriptor_ascii(libusb_device_handle *handle, uint8_t index,
                                                       unsigned char *data, int size)
{
    assert(context.active && handle->device->refs && data);
    if (index != 2 || size < 3) return LIBUSB_ERROR_INVALID_PARAM;
    memcpy(data, "AB", 3);
    return 2;
}

API const char * LIBUSB_CALL libusb_error_name(int status)
{
    if (status == LIBUSB_ERROR_BUSY) return "LIBUSB_ERROR_BUSY";
    return status == LIBUSB_ERROR_ACCESS ? "LIBUSB_ERROR_ACCESS" : "LIBUSB_FIXTURE_ERROR";
}

API int LIBUSB_CALL libusb_alloc_streams(libusb_device_handle *handle, uint32_t count,
                                       unsigned char *endpoints, int length)
{
    assert(context.active && handle->device->refs);
    if (length != 2 || endpoints[0] != 131 || endpoints[1] != 4) return LIBUSB_ERROR_NOT_SUPPORTED;
    if (handle->streams) return LIBUSB_ERROR_BUSY;
    handle->stream_free_failure = count == 9;
    handle->streams = count > 3 ? 3 : (int)count;
    return handle->streams;
}

API int LIBUSB_CALL libusb_free_streams(libusb_device_handle *handle, unsigned char *endpoints,
                                       int length)
{
    assert(context.active && handle->streams && length == 2 && endpoints[0] == 131 && endpoints[1] == 4);
    for (unsigned i = 0; i < queued; ++i) {
        const struct libusb_transfer *transfer = pending[i].transfer;
        assert(transfer->dev_handle != handle || transfer->type != LIBUSB_TRANSFER_TYPE_BULK_STREAM);
    }
    if (handle->stream_free_failure) {
        handle->stream_free_failure = 0;
        return LIBUSB_ERROR_IO;
    }
    handle->streams = 0;
    return 0;
}

API unsigned char * LIBUSB_CALL libusb_dev_mem_alloc(libusb_device_handle *handle, size_t size)
{
    assert(context.active && handle->device->refs);
    if ((size != 64 && size != 65) || handle->dma) return NULL;
    handle->dma = calloc(size, 1);
    handle->dma_size = size;
    handle->dma_free_failure = size == 65;
    return handle->dma;
}

static int uses_dma(const struct libusb_transfer *transfer)
{
    const libusb_device_handle *handle = transfer->dev_handle;
    const uintptr_t buffer = (uintptr_t)transfer->buffer;
    const uintptr_t base = (uintptr_t)handle->dma;
    return base && buffer >= base && buffer - base < handle->dma_size;
}

API int LIBUSB_CALL libusb_dev_mem_free(libusb_device_handle *handle, unsigned char *buffer,
                                       size_t size)
{
    assert(context.active && handle->dma == buffer && handle->dma_size == size);
    for (unsigned i = 0; i < queued; ++i) {
        const struct libusb_transfer *transfer = pending[i].transfer;
        assert(transfer->dev_handle != handle || !uses_dma(transfer));
    }
    if (handle->dma_free_failure) {
        handle->dma_free_failure = 0;
        return LIBUSB_ERROR_IO;
    }
    free(buffer);
    handle->dma = NULL;
    return 0;
}

#if LIBUSB_API_VERSION >= 0x0100010C
API int LIBUSB_CALL libusb_endpoint_supports_raw_io(libusb_device_handle *handle, uint8_t endpoint)
{
    assert(context.active && handle->device->refs);
    if (endpoint == 132) return LIBUSB_ERROR_NOT_FOUND;
    return endpoint == 131;
}

API int LIBUSB_CALL libusb_endpoint_set_raw_io(libusb_device_handle *handle, uint8_t endpoint,
                                               int enable)
{
    assert(context.active && handle->device->refs && (enable == 0 || enable == 1));
    if (endpoint != 131) return LIBUSB_ERROR_NOT_SUPPORTED;
    for (unsigned i = 0; i < queued; ++i) {
        const struct libusb_transfer *transfer = pending[i].transfer;
        if (transfer->dev_handle == handle && transfer->endpoint == endpoint) return LIBUSB_ERROR_BUSY;
    }
    handle->raw_io = enable;
    return 0;
}

API int LIBUSB_CALL libusb_get_max_raw_io_transfer_size(libusb_device_handle *handle, uint8_t endpoint)
{
    assert(context.active && handle->device->refs);
    return endpoint == 131 ? 65536 : LIBUSB_ERROR_NOT_SUPPORTED;
}
#endif

typedef struct {
    uint32_t stream_id;
    struct libusb_transfer native;
} FixtureTransfer;

static FixtureTransfer *fixture_transfer(struct libusb_transfer *transfer)
{
    return (FixtureTransfer *)((unsigned char *)transfer - offsetof(FixtureTransfer, native));
}

API void LIBUSB_CALL libusb_transfer_set_stream_id(struct libusb_transfer *transfer, uint32_t id)
{
    fixture_transfer(transfer)->stream_id = id;
}

API uint32_t LIBUSB_CALL libusb_transfer_get_stream_id(struct libusb_transfer *transfer)
{
    return fixture_transfer(transfer)->stream_id;
}

API struct libusb_transfer * LIBUSB_CALL libusb_alloc_transfer(int packets)
{
    assert(context.active && packets >= 0);
    if (packets == 13) return NULL;
#ifdef XL_USB_FIXTURE_UCRT
    if (!fixture_heap) fixture_heap = LoadLibraryExW(L"ucrtbase.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    assert(fixture_heap);
#endif
    FixtureTransfer *transfer =
        calloc(1, sizeof(*transfer) + (size_t)packets * sizeof(transfer->native.iso_packet_desc[0]));
    if (!transfer) return NULL;
    ++allocated_transfers;
    return &transfer->native;
}

API void LIBUSB_CALL libusb_free_transfer(struct libusb_transfer *transfer)
{
    if (!transfer) return;
    for (unsigned i = 0; i < queued; ++i) assert(pending[i].transfer != transfer);
    assert(allocated_transfers);
    --allocated_transfers;
    if (transfer->flags & LIBUSB_TRANSFER_FREE_BUFFER) {
        if (transfer->buffer) ++freed_transfer_buffers;
#ifdef XL_USB_FIXTURE_UCRT
        union { FARPROC address; void (__cdecl *release)(void *); } heap;
        heap.address = GetProcAddress(fixture_heap, "free");
        assert(heap.address);
        heap.release(transfer->buffer);
#else
        free(transfer->buffer);
#endif
    }
    free(fixture_transfer(transfer));
}

API unsigned xl_usb_fixture_freed_transfer_buffers(void)
{
    return freed_transfer_buffers;
}

API unsigned xl_usb_fixture_live_transfers(void)
{
    return allocated_transfers;
}

API int LIBUSB_CALL libusb_submit_transfer(struct libusb_transfer *transfer)
{
    assert(context.active && transfer->dev_handle->device->refs && transfer->buffer);
    if (storage.phase) {
        int status = storage_submit(transfer);
        if (status) return status;
    }
    if (transfer->timeout == 123) assert(uses_dma(transfer));
    if (transfer->dev_handle->raw_io && transfer->endpoint == 131 &&
        (transfer->length % 4 || transfer->length > 65536)) return LIBUSB_ERROR_INVALID_PARAM;
    if (transfer->timeout == 77 && !rejected_submission) {
        rejected_submission = 1;
        return LIBUSB_ERROR_IO;
    }
    assert(queued < sizeof(pending) / sizeof(pending[0]));
    for (unsigned i = 0; i < queued; ++i) assert(pending[i].transfer != transfer);
    pending[queued++] = (Pending){transfer, 0};
    return 0;
}

API int LIBUSB_CALL libusb_cancel_transfer(struct libusb_transfer *transfer)
{
    for (unsigned i = 0; i < queued; ++i) {
        if (pending[i].transfer == transfer && !pending[i].cancelled) {
            pending[i].cancelled = 1;
            return 0;
        }
    }
    return LIBUSB_ERROR_NOT_FOUND;
}

API int LIBUSB_CALL libusb_has_capability(uint32_t capability)
{
    return capability == LIBUSB_CAP_HAS_CAPABILITY || capability == LIBUSB_CAP_HAS_HOTPLUG;
}

API int LIBUSB_CALL libusb_hotplug_register_callback(libusb_context *ctx, int events, int flags,
    int vendor, int product, int device_class, libusb_hotplug_callback_fn callback, void *userdata,
    libusb_hotplug_callback_handle *handle)
{
    assert(ctx == &context && ctx->active && callback && userdata && handle);
    assert(next_hotplug < sizeof(hotplug) / sizeof(hotplug[0]));
    if (vendor == 0xfffe) return LIBUSB_ERROR_NO_MEM;
    if (vendor == 0xfffd) return LIBUSB_ERROR_NOT_SUPPORTED;
    const int matches = (vendor == -1 || vendor == 0x4567) && (product == -1 || product == 0x89ab) &&
        (device_class == -1 || device_class == 0);
    const unsigned index = next_hotplug++;
    hotplug[index] = (Hotplug){callback, userdata, events, 0, matches};
    if ((flags & LIBUSB_HOTPLUG_ENUMERATE) && (events & LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED)) {
        if (vendor == 0xfffc) {
            hotplug[index].removed = 1;
            return LIBUSB_ERROR_IO;
        }
        if (matches) {
            for (unsigned i = 0; i < 2; ++i) {
                libusb_device *device = libusb_ref_device(&devices[i]);
                callback(ctx, device, LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED, userdata);
                libusb_unref_device(device);
            }
        }
    }
    *handle = (libusb_hotplug_callback_handle)index;
    return 0;
}

API void LIBUSB_CALL libusb_hotplug_deregister_callback(libusb_context *ctx,
                                                      libusb_hotplug_callback_handle handle)
{
    assert(ctx == &context && ctx->active && handle >= 0 && (unsigned)handle < next_hotplug);
    assert(hotplug[handle].callback && !hotplug[handle].removed);
    hotplug[handle].removed = 1;
}

API void * LIBUSB_CALL libusb_hotplug_get_user_data(libusb_context *ctx,
                                                  libusb_hotplug_callback_handle handle)
{
    assert(ctx == &context && ctx->active && handle >= 0 && (unsigned)handle < next_hotplug);
    return hotplug[handle].callback ? hotplug[handle].userdata : NULL;
}

static void dispatch_hotplug(libusb_context *ctx)
{
    const libusb_hotplug_event event = hotplug_iteration++ % 2 ? LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT :
        LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED;
    const unsigned limit = next_hotplug;
    for (unsigned i = 0; i < limit; ++i) {
        Hotplug *watch = &hotplug[i];
        if (!watch->removed && watch->callback && watch->matches && (watch->events & event)) {
            libusb_device *device = libusb_ref_device(&devices[1]);
            int stop = watch->callback(ctx, device, event, watch->userdata);
            // Model a dispatcher that already acquired callback userdata when
            // deregistration marked the watch. The event lock is still held.
            if (!stop && watch->removed) assert(watch->callback(ctx, device, event, watch->userdata) == 0);
            if (stop) watch->removed = 1;
            libusb_unref_device(device);
        }
    }
    for (unsigned i = 0; i < limit; ++i) {
        if (hotplug[i].removed) hotplug[i].callback = NULL;
    }
}

API int LIBUSB_CALL libusb_try_lock_events(libusb_context *ctx)
{
    ctx = resolve_context(ctx);
    assert(ctx == &context && ctx->active);
    if (event_lock) return 1;
    event_lock = 1;
    return 0;
}

API void LIBUSB_CALL libusb_unlock_events(libusb_context *ctx)
{
    ctx = resolve_context(ctx);
    assert(ctx == &context && ctx->active && event_lock);
    event_lock = 0;
}

API void LIBUSB_CALL libusb_lock_events(libusb_context *ctx)
{
    assert(libusb_try_lock_events(ctx) == 0);
}

API int LIBUSB_CALL libusb_event_handler_active(libusb_context *ctx)
{
    assert(ctx == &context && ctx->active);
    return event_lock;
}

API int LIBUSB_CALL libusb_event_handling_ok(libusb_context *ctx)
{
    assert(ctx == &context && ctx->active && event_lock);
    return 1;
}

API void LIBUSB_CALL libusb_lock_event_waiters(libusb_context *ctx)
{
    ctx = resolve_context(ctx);
    assert(ctx == &context && ctx->active && !waiters_lock);
    waiters_lock = 1;
}

API void LIBUSB_CALL libusb_unlock_event_waiters(libusb_context *ctx)
{
    ctx = resolve_context(ctx);
    assert(ctx == &context && ctx->active && waiters_lock);
    waiters_lock = 0;
}

API int LIBUSB_CALL libusb_wait_for_event(libusb_context *ctx, struct timeval *timeout)
{
    assert(ctx == &context && ctx->active && waiters_lock);
    record_event_wait(EVENT_WAITERS, timeout);
    ++waiter_calls;
    if (!timeout) return 0;
    assert(timeout->tv_sec >= 0 && timeout->tv_usec >= 0 && timeout->tv_usec < 1000000);
    if (waiter_wake_countdown > 0 && --waiter_wake_countdown == 0) return 0;
    return 1;
}

API void LIBUSB_CALL libusb_set_pollfd_notifiers(libusb_context *ctx, libusb_pollfd_added_cb added,
                                              libusb_pollfd_removed_cb removed, void *userdata)
{
    assert(!ctx ? default_users && context.active : ctx == &context && ctx->active);
    assert(added ? !poll_userdata : !ctx && !removed);
    poll_added = added;
    poll_removed = removed;
    poll_userdata = userdata;
}

API int LIBUSB_CALL libusb_pollfds_handle_timeouts(libusb_context *ctx)
{
    assert(ctx == &context && ctx->active);
    return 0;
}

API const struct libusb_pollfd ** LIBUSB_CALL libusb_get_pollfds(libusb_context *ctx)
{
    static const struct libusb_pollfd first = {4, 1}, second = {17, 5};
    assert(ctx == &context && ctx->active && event_lock);
    const struct libusb_pollfd **list = calloc(3, sizeof(*list));
    if (list) {
        list[0] = &first;
        list[1] = &second;
    }
    return list;
}

API void LIBUSB_CALL libusb_free_pollfds(const struct libusb_pollfd **list)
{
    assert(event_lock);
    free((void *)list);
}

static void fill_completion(Pending request)
{
    struct libusb_transfer *transfer = request.transfer;
    if (storage.phase) {
        assert(!request.cancelled);
        storage_complete(transfer);
        return;
    }
    if (transfer->type == LIBUSB_TRANSFER_TYPE_ISOCHRONOUS) {
        const bool uniform = transfer->timeout == 66;
        const bool reused = transfer->timeout == 67;
        const unsigned first = reused ? 1u : 2u;
        const unsigned second = uniform ? 2u : reused ? 4u : 5u;
        assert(transfer->num_iso_packets == 2 && transfer->length == (int)(first + second));
        struct libusb_iso_packet_descriptor *packets = transfer->iso_packet_desc;
        assert(packets[0].length == first && packets[1].length == second);
        if (transfer->endpoint & LIBUSB_ENDPOINT_IN) {
            memcpy(transfer->buffer, "Q", 1);
            memcpy(transfer->buffer + first, "S\0\xff", uniform ? 2 : 3);
        } else if (reused) {
            assert(!memcmp(transfer->buffer, "ABC\0D", 5));
        } else {
            assert(!memcmp(transfer->buffer, "N\0other", 7));
        }
        packets[0].status = LIBUSB_TRANSFER_COMPLETED;
        packets[0].actual_length = 1;
        packets[1].status = LIBUSB_TRANSFER_TIMED_OUT;
        packets[1].actual_length = uniform ? 2u : 3u;
        transfer->actual_length = 0;
    } else if (transfer->type == LIBUSB_TRANSFER_TYPE_CONTROL) {
        const struct libusb_control_setup *setup = libusb_control_transfer_get_setup(transfer);
        unsigned char *data = libusb_control_transfer_get_data(transfer);
        assert(transfer->length == (int)LIBUSB_CONTROL_SETUP_SIZE + libusb_le16_to_cpu(setup->wLength));
        if (setup->bRequest == LIBUSB_REQUEST_GET_DESCRIPTOR) {
            assert(setup->bmRequestType == 128 && libusb_le16_to_cpu(setup->wValue) == 256);
            assert(libusb_le16_to_cpu(setup->wIndex) == 0 && libusb_le16_to_cpu(setup->wLength) == 18);
            memcpy(data, "\x12\x01\0\x02", 4);
            transfer->actual_length = 4;
        } else if (setup->bmRequestType == 0xc1) {
            assert(setup->bRequest == 77 && libusb_le16_to_cpu(setup->wValue) == UINT16_MAX);
            assert(libusb_le16_to_cpu(setup->wIndex) == 0x8001);
            assert(libusb_le16_to_cpu(setup->wLength) == 8);
            memcpy(data, "C\0\xff", 3);
            transfer->actual_length = 3;
        } else {
            assert(setup->bRequest == 77 && libusb_le16_to_cpu(setup->wValue) == UINT16_MAX);
            assert(libusb_le16_to_cpu(setup->wIndex) == 0x8001);
            assert(setup->bmRequestType == 0x41 && libusb_le16_to_cpu(setup->wLength) == 3);
            assert(!memcmp(data, "R\0Q", 3));
            transfer->actual_length = 2;
        }
    } else if (transfer->type == LIBUSB_TRANSFER_TYPE_BULK_STREAM) {
        const uint32_t stream = libusb_transfer_get_stream_id(transfer);
        assert(stream > 0 && stream <= (uint32_t)transfer->dev_handle->streams && transfer->length >= 3);
        if (transfer->endpoint == 131) memcpy(transfer->buffer, "B\0S", 3);
        else assert(transfer->endpoint == 4 && !memcmp(transfer->buffer, "W\0S", 3));
        transfer->actual_length = 3;
    } else {
        assert(transfer->type == LIBUSB_TRANSFER_TYPE_BULK ||
               transfer->type == LIBUSB_TRANSFER_TYPE_INTERRUPT);
        if (transfer->endpoint & LIBUSB_ENDPOINT_IN) {
            assert(transfer->length >= 2);
            if (transfer->timeout == 67) assert(transfer->length == 2);
            memcpy(transfer->buffer, "P\0", 2);
            transfer->actual_length = 2;
        } else {
            assert(transfer->endpoint == 4 && transfer->length == 3);
            assert(!memcmp(transfer->buffer, "O\0P", 3));
            assert(transfer->flags & LIBUSB_TRANSFER_ADD_ZERO_PACKET);
            transfer->actual_length = 1;
        }
    }
    if (request.cancelled) transfer->status = LIBUSB_TRANSFER_CANCELLED;
    else if (transfer->timeout == 17) transfer->status = LIBUSB_TRANSFER_TIMED_OUT;
    else transfer->status = LIBUSB_TRANSFER_COMPLETED;
}

API int LIBUSB_CALL libusb_handle_events_locked(libusb_context *ctx, struct timeval *timeout)
{
    ctx = resolve_context(ctx);
    assert(ctx == &context && ctx->active && event_lock && timeout->tv_usec < 1000000);
    record_event_wait(EVENT_LOCKED, timeout);
    if (interrupted) {
        interrupted = 0;
        return LIBUSB_ERROR_INTERRUPTED;
    }
    dispatch_hotplug(ctx);
    if (queued) {
        const Pending request = pending[0];
        memmove(pending, pending + 1, (--queued) * sizeof(pending[0]));
        fill_completion(request);
        const uint8_t flags = request.transfer->flags;
        if (request.transfer->callback) {
            libusb_lock_event_waiters(ctx);
            request.transfer->callback(request.transfer);
            libusb_unlock_event_waiters(ctx);
        }
        if (flags & LIBUSB_TRANSFER_FREE_TRANSFER) libusb_free_transfer(request.transfer);
    }
    return 0;
}

API int LIBUSB_CALL libusb_handle_events_timeout(libusb_context *ctx, struct timeval *timeout)
{
    return libusb_handle_events_timeout_completed(ctx, timeout, NULL);
}

API int LIBUSB_CALL libusb_handle_events_timeout_completed(libusb_context *ctx, struct timeval *timeout,
                                                          int *complete)
{
    assert(libusb_try_lock_events(ctx) == 0);
    int status = complete && *complete ? 0 : libusb_handle_events_locked(ctx, timeout);
    record_event_wait(complete ? EVENT_COMPLETION_TIMED : EVENT_TIMED, timeout);
    libusb_unlock_events(ctx);
    return status;
}

API int LIBUSB_CALL libusb_handle_events_completed(libusb_context *ctx, int *complete)
{
    struct timeval timeout = {60, 0};
    int status = libusb_handle_events_timeout_completed(ctx, &timeout, complete);
    record_event_wait(EVENT_COMPLETION_BLOCKING, &timeout);
    return status;
}

API int LIBUSB_CALL libusb_handle_events(libusb_context *ctx)
{
    struct timeval timeout = {60, 0};
    int status = libusb_handle_events_timeout(ctx, &timeout);
    record_event_wait(EVENT_BLOCKING, &timeout);
    return status;
}

API void LIBUSB_CALL libusb_interrupt_event_handler(libusb_context *ctx)
{
    assert(ctx == &context && ctx->active);
    interrupted = 1;
}

API int LIBUSB_CALL libusb_get_next_timeout(libusb_context *ctx, struct timeval *timeout)
{
    assert(ctx == &context && ctx->active);
    if (!queued) return 0;
    timeout->tv_sec = 0;
    timeout->tv_usec = 17000;
    return 1;
}
