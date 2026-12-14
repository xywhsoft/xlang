#ifndef XL6_REDIS_POOL_REFERENCE_H
#define XL6_REDIS_POOL_REFERENCE_H

#include "client_reference.h"

int xredisSamplePool(xvalue* engine, xvalue* address, size_t count, bool shared,
                    bool ping, RedisSample* output);

#endif
