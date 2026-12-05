#ifndef XLANG_XHTTP_ORIGIN_REFERENCE_H
#define XLANG_XHTTP_ORIGIN_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_origin.h"

int xhttpBenchOriginParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchOriginSame(const xhttporigin* left, const xhttporigin* right, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchOriginWrite(const xhttporigin* origin, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchOriginList(const xhttporigin* left, const xhttporigin* right, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchOriginCursor(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);

#endif
