#ifndef XLANG_XHTTP_AUTH_FIELDS_REFERENCE_H
#define XLANG_XHTTP_AUTH_FIELDS_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_auth.h"

int xhttpBenchAuthParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchAuthWrite(xbytesview scheme, xbytesview data, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchExtParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchExtRead(xbytesview charset, xbytesview language, xbytesview data, void* output, size_t capacity,
    uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchExtBuild(xbytesview language, xbytesview bytes, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchDigestAlgorithm(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);

#endif
