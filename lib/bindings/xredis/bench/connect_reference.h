#ifndef XL6_REDIS_CONNECT_REFERENCE_H
#define XL6_REDIS_CONNECT_REFERENCE_H

#include "client_reference.h"

int xredisSampleConnect(xvalue* engine, xvalue* address, size_t count, bool refill, RedisSample* output);

#endif
