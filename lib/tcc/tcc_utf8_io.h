#ifndef TCC_UTF8_IO_H
#define TCC_UTF8_IO_H

#include <stdio.h>
#include <stddef.h>

int tcc_utf8_open(const char *path, int flags, ...);
FILE *tcc_utf8_fopen(const char *path, const char *mode);
int tcc_utf8_unlink(const char *path);
void *tcc_utf8_load_dll(const char *path);

typedef struct TCCPeOutput {
    wchar_t *target;
    wchar_t *temp;
} TCCPeOutput;

FILE *tcc_utf8_pe_open(TCCPeOutput *out, const char *path);
int tcc_utf8_pe_finish(TCCPeOutput *out, int error);

#endif
