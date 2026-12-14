#ifndef XL6_REDIS_SESSION_REFERENCE_H
#define XL6_REDIS_SESSION_REFERENCE_H

#include "client_reference.h"

int xredisSampleSession(xvalue* engine, xvalue* address, size_t count, bool reading, RedisSample* output);

#endif
