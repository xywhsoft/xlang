#ifndef XL6_XREDIS_BENCH_REFERENCE_H
#define XL6_XREDIS_BENCH_REFERENCE_H

#include "xlang_xredis.h"

typedef struct RedisHeap {
    uint64 Allocations;
    uint64 Reallocations;
} RedisHeap;

void xredisBenchHeap(RedisHeap* output);
double xredisBenchRun(void* buffer, size_t capacity, bool write, size_t count);

#endif
