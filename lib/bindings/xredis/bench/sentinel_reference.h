#ifndef XL6_REDIS_SENTINEL_REFERENCE_H
#define XL6_REDIS_SENTINEL_REFERENCE_H

#include "client_reference.h"

int xredisSampleSentinel(xvalue* engine, xvalue* address, size_t count, int scenario, RedisSample* output);

#endif
