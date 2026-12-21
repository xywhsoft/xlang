#ifndef XL6_HTTP_FUTURE_REFERENCE_H
#define XL6_HTTP_FUTURE_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct FutureHeap {
    uint64 Allocations;
    uint64 Reallocations;
} FutureHeap;

void futureBenchHeap(FutureHeap*);
bool futureBenchRead(xfuture*, int, int);
bool futureBenchSubmit(xhttpconn*, xvalue*, const char*);

#endif
