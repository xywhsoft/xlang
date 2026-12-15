#pragma once

#include <pdfio-private.h>

int xl_pdfio_open_utf8(const char *path, int flags, ...);
int xl_pdfio_unlink_utf8(const char *path);
const char *xl_pdfio_temp_directory(char *path, size_t capacity);
#undef open
#define open xl_pdfio_open_utf8
#undef unlink
#define unlink xl_pdfio_unlink_utf8
