#ifndef XL6_XREDIS_COMPAT_BENCH_H
#define XL6_XREDIS_COMPAT_BENCH_H
#include "xlang_xredis.h"

typedef struct CompatHeap {
    uint64 Allocations;
    uint64 Reallocations;
} CompatHeap;

void redisCompatHeap(CompatHeap* out);
double redisCompatRun(int scenario, size_t count);
#endif
