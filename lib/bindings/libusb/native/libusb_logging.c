#include "libusb_logging.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct XlUsbLogListener {
    atomic_uint refs;
    XlUsbLogCallback callback;
    void *user;
    XlUsbAsyncOwner owner;
} LogListener;

static atomic_flag registry_lock = ATOMIC_FLAG_INIT;
static atomic_uint_fast64_t failures;
static Usb *contexts;
static Usb *fallback_context;
static Usb *default_context;
static LogListener *global_listener;
static LogListener *default_listener;
static _Thread_local Usb *initializing;
static _Thread_local bool dispatching;

static void lock_registry(void)
{
    while (atomic_flag_test_and_set_explicit(&registry_lock, memory_order_acquire)) {}
}

static void unlock_registry(void)
{
    atomic_flag_clear_explicit(&registry_lock, memory_order_release);
}

static LogListener *hold(LogListener *listener)
{
    if (listener) atomic_fetch_add_explicit(&listener->refs, 1, memory_order_relaxed);
    return listener;
}

static void release(LogListener *listener)
{
    if (!listener || atomic_fetch_sub_explicit(&listener->refs, 1, memory_order_acq_rel) != 1)
        return;
    listener->owner.Drop(listener->owner.reference.Data);
    free(listener);
}

static int new_listener(XlUsbLogCallback callback, void *user, const XlUsbAsyncOwner *owner,
                        LogListener **result)
{
    *result = NULL;
    if (!callback) return 0;
    if (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop)
        return LIBUSB_ERROR_INVALID_PARAM;
    LogListener *listener = malloc(sizeof(*listener));
    if (!listener) return LIBUSB_ERROR_NO_MEM;
    if (!owner->Hold(owner->reference.Data)) {
        free(listener);
        return LIBUSB_ERROR_OTHER;
    }
    atomic_init(&listener->refs, 1);
    listener->callback = callback;
    listener->user = user;
    listener->owner = *owner;
    *result = listener;
    return 0;
}

static void deliver(LogListener *listener, libusb_context *native, enum libusb_log_level level,
                    const char *message)
{
    if (!listener) return;
    if (!dispatching) {
        dispatching = true;
        ++xl_usb_callback_depth;
        if (listener->callback(native, (int)level, (void *)message, listener->user))
            atomic_fetch_add_explicit(&failures, 1, memory_order_relaxed);
        --xl_usb_callback_depth;
        dispatching = false;
    }
    release(listener);
}

static void LIBUSB_CALL global_message(libusb_context *native, enum libusb_log_level level,
                                       const char *message)
{
    lock_registry();
    LogListener *listener = hold(global_listener);
    unlock_registry();
    /* Keep libusb's regular stderr output when no process callback is installed. */
    if (!listener || dispatching) fputs(message, stderr);
    deliver(listener, native, level, message);
}

static void LIBUSB_CALL context_message(libusb_context *native, enum libusb_log_level level,
                                        const char *message)
{
    lock_registry();
    Usb *context = contexts;
    for (; context; context = context->log_next) {
        if (context->log_native == native) break;
    }
    if (!context && initializing &&
        (!initializing->log_native || initializing->log_native == native)) {
        context = initializing;
        context->log_native = native;
    }
    LogListener *listener = context ? hold(context->log_listener) : NULL;
    unlock_registry();
    deliver(listener, native, level, message);
}

static void LIBUSB_CALL default_message(libusb_context *native, enum libusb_log_level level,
                                        const char *message)
{
    lock_registry();
    LogListener *listener = default_context ? hold(default_context->log_listener) : NULL;
    unlock_registry();
    deliver(listener, native, level, message);
}

int xl_usb_logging_init(Usb *context, const libusb_init_option *options, int count)
{
    if (count >= INT_MAX || (size_t)(count + 1) > SIZE_MAX / sizeof(*options))
        return LIBUSB_ERROR_INVALID_PARAM;
    libusb_init_option local[8];
    libusb_init_option *native = count < 8 ? local : malloc((size_t)(count + 1) * sizeof(*native));
    if (!native) return LIBUSB_ERROR_NO_MEM;
    bool hook_requested = false;
    for (int i = 0; i < count; ++i) {
        if (options[i].option == LIBUSB_OPTION_LOG_CB) hook_requested = true;
    }
    libusb_log_cb dispatch = context->is_default ? default_message : context_message;
    int native_count = count;
    if (!hook_requested) {
        native[0] = (libusb_init_option){.option = LIBUSB_OPTION_LOG_CB,
            .value.log_cbval = dispatch};
        if (count) memcpy(native + 1, options, (size_t)count * sizeof(*native));
        ++native_count;
    } else {
        memcpy(native, options, (size_t)count * sizeof(*native));
        for (int i = 0; i < count; ++i) {
            if (native[i].option == LIBUSB_OPTION_LOG_CB)
                native[i].value.log_cbval = dispatch;
        }
    }
    lock_registry();
    if (!context->log_override && !hook_requested) context->log_listener = hold(default_listener);
    if (context->is_default) default_context = context;
    unlock_registry();

    Usb *previous = initializing;
    initializing = context;
    const int status = libusb_init_context(context->is_default ? NULL : &context->native,
                                           native, native_count);
    initializing = previous;
    if (context->is_default) {
        // A default context created by another caller ignores initialization options.
        if (status) xl_usb_logging_remove_context(context);
        else libusb_set_log_cb(NULL, default_message, LIBUSB_LOG_CB_CONTEXT);
    } else if (!status) {
        lock_registry();
        context->log_native = context->native;
        context->log_next = contexts;
        contexts = context;
        if (!fallback_context) fallback_context = context;
        unlock_registry();
    }
    if (native != local) free(native);
    return status;
}

void xl_usb_logging_remove_context(Usb *context)
{
    lock_registry();
    if (default_context == context) default_context = NULL;
    if (fallback_context == context) fallback_context = NULL;
    Usb **link = &contexts;
    while (*link && *link != context) link = &(*link)->log_next;
    if (*link) *link = context->log_next;
    unlock_registry();
}

void xl_usb_logging_dispose(Usb *context)
{
    release(context->log_listener);
}

static LogListener *replace_global(LogListener *next)
{
    LogListener *prior = global_listener;
    global_listener = hold(next);
    if ((prior != NULL) != (next != NULL))
        libusb_set_log_cb(NULL, next ? global_message : NULL, LIBUSB_LOG_CB_GLOBAL);
    return prior;
}

XL_USB_API int xl_usb_set_log_callback(void *handle, int mode, XlUsbLogCallback callback,
                                       void *user, const XlUsbAsyncOwner *owner)
{
    Usb *context = handle;
    const int valid_modes = LIBUSB_LOG_CB_GLOBAL | LIBUSB_LOG_CB_CONTEXT;
    if (!mode || (mode & ~valid_modes) || ((mode & LIBUSB_LOG_CB_CONTEXT) && !context))
        return LIBUSB_ERROR_INVALID_PARAM;
    LogListener *next;
    int status = new_listener(callback, user, owner, &next);
    if (status) return status;
    LogListener *previous_context = NULL;
    LogListener *previous_global = NULL;
    lock_registry();
    if (mode & LIBUSB_LOG_CB_CONTEXT) {
        previous_context = context->log_listener;
        context->log_listener = hold(next);
        context->log_override = true;
    }
    if (mode & LIBUSB_LOG_CB_GLOBAL) previous_global = replace_global(next);
    unlock_registry();
    release(previous_global);
    release(previous_context);
    release(next);
    return 0;
}

XL_USB_API int xl_usb_set_default_log_callback(XlUsbLogCallback callback, void *user,
                                               const XlUsbAsyncOwner *owner)
{
    LogListener *next;
    const int status = new_listener(callback, user, owner, &next);
    if (status) return status;
    lock_registry();
    LogListener *previous_default = default_listener;
    default_listener = hold(next);
    LogListener *previous_global = replace_global(next);
    LogListener *previous_context = NULL;
    Usb *effective = default_context ? default_context : fallback_context;
    if (effective) {
        previous_context = effective->log_listener;
        effective->log_listener = hold(next);
    }
    unlock_registry();
    release(previous_default);
    release(previous_global);
    release(previous_context);
    release(next);
    return 0;
}

XL_USB_API const char *xl_usb_log_message(void *message)
{
    return message;
}

XL_USB_API uint64_t xl_usb_log_callback_failures(void)
{
    return atomic_load_explicit(&failures, memory_order_relaxed);
}
