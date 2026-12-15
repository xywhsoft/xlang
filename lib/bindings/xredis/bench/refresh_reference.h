#ifndef XL6_REDIS_REFRESH_REFERENCE_H
#define XL6_REDIS_REFRESH_REFERENCE_H

#include "client_reference.h"

int xredisSampleRefresh(xvalue* engine, size_t count, int scenario, RedisSample* output);

#endif
