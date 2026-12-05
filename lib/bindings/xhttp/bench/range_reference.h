#ifndef XLANG_XHTTP_RANGE_REFERENCE_H
#define XLANG_XHTTP_RANGE_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_range.h"

int xhttpBenchRangeParse(xbytesview wire, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchRangeBuild(const xhttprangespec* specs, size_t count, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchRangesResolve(xbytesview set, uint64 length, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchMultipartLength(const xhttpbyterange* ranges, size_t count, uint64 length, xbytesview type,
    xbytesview boundary, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchMultipartHead(const xhttpbyterange* range, uint64 length, xbytesview type, xbytesview boundary,
    void* output, size_t capacity, uint64 iterations, XhttpHeadersBenchResult* result);

#endif
