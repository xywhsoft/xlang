#ifndef XLANG_XHTTP_DIGEST_WIRE_REFERENCE_H
#define XLANG_XHTTP_DIGEST_WIRE_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_digest.h"

int xhttpBenchDigestQuery(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchDigestRead(xbytesview wire, void* decoded, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchDigestInfoRead(xbytesview wire, uint32 algorithm, void* decoded, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchDigestRewrite(xbytesview wire, void* decoded, size_t decodeCapacity, void* output, size_t outputCapacity,
    uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchDigestOwnedField(const void* decoded, size_t capacity, const XL6XhttpDigestSlice* field,
    uint64 iterations, XhttpHeadersBenchResult* result);

#endif
