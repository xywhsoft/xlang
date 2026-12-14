#ifndef XL6_REDIS_CLIENT_REFERENCE_H
#define XL6_REDIS_CLIENT_REFERENCE_H

#include "xlang_xredis.h"

typedef struct RedisSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} RedisSample;

void xredisSampleHeap(RedisSample* output);
int xredisSampleClient(xvalue* engine, xvalue* address, size_t count, bool info, RedisSample* output);

#endif
