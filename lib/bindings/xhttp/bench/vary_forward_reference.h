#ifndef XLANG_XHTTP_VARY_FORWARD_REFERENCE_H
#define XLANG_XHTTP_VARY_FORWARD_REFERENCE_H

#include "headers_reference.h"
#include "xlang_xhttp_forward.h"
#include "xlang_xhttp_vary.h"

int xhttpBenchVaryPlan(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchVaryFirst(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchVaryWrite(const xhttpheaders* headers, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchForwardField(const xhttpheaders* headers, xbytesview name, uint64 iterations,
    XhttpHeadersBenchResult* result);
int xhttpBenchForwardBudget(xbytesview value, void* output, size_t capacity, uint64 iterations,
    XhttpHeadersBenchResult* result);

#endif
