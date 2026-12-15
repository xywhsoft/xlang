#ifndef XL6_STATIC_REFERENCE_H
#define XL6_STATIC_REFERENCE_H

#include "xlang_xhttp_server_runtime.h"

typedef struct StaticHeap {
    uint64 Allocations;
    uint64 Reallocations;
} StaticHeap;

void staticBenchHeap(StaticHeap* result);
bool staticBenchWrite(int n);
bool staticBenchMap(int n);
bool staticBenchPlan(const xhttpheaders* headers, int n);
bool staticBenchResponse(const xhttpstaticplan* plan, const void* ranges, size_t bytes,
                         void* workspace, size_t capacity, int n);

#endif
