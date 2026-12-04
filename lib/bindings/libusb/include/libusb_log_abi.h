#ifndef XLANG_LIBUSB_LOG_ABI_H
#define XLANG_LIBUSB_LOG_ABI_H

#include "libusb_binding_abi.h"
#include "libusb_async_abi.h"

typedef int (*XlUsbLogCallback)(void *context, int level, void *message, void *user);

void *xl_usb_context_allocate(void);
int xl_usb_init_context_prepared(void *context, const libusb_init_option *options, int count);
int xl_usb_set_log_callback(void *context, int mode, XlUsbLogCallback callback,
                             void *user, const XlUsbAsyncOwner *owner);
const char *xl_usb_log_message(void *message);
uint64_t xl_usb_log_callback_failures(void);

#endif
