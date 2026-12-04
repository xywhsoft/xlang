#ifndef XLANG_LIBUSB_LOGGING_H
#define XLANG_LIBUSB_LOGGING_H

#include "libusb_internal.h"
#include "../include/libusb_log_abi.h"

int xl_usb_logging_init(Usb *context, const libusb_init_option *options, int count);
void xl_usb_logging_dispose(Usb *context);
void xl_usb_logging_remove_context(Usb *context);

#endif
