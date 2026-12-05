#ifndef XL6_XHTTP_SSE_RETRY_REFERENCE_H
#define XL6_XHTTP_SSE_RETRY_REFERENCE_H

#include "xlang_xhttp_retry_after.h"
#include "xlang_xhttp_sse.h"

typedef struct XhttpSseMeasurement {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpSseMeasurement;

int xhttpBenchRetryAfter(xbytesview field, uint64 iterations, XhttpSseMeasurement* result);
int xhttpBenchSseRead(xbytesview wire, uint64 iterations, XhttpSseMeasurement* result);
int xhttpBenchSseSnapshot(xbytesview wire, uint64 iterations, XhttpSseMeasurement* result);

#endif
