#pragma once

#include <pdfio-private.h>

int xl_pdfio_open_utf8(const char *path, int flags, ...);
#undef open
#define open xl_pdfio_open_utf8
