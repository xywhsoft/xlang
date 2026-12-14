#ifndef XL6_REDIS_TRACKING_REFERENCE_H
#define XL6_REDIS_TRACKING_REFERENCE_H

#include "client_reference.h"

int xredisSampleInspect(const xredisreply* reply, size_t count, bool role, RedisSample* output);
int xredisSampleTracking(xvalue* engine, xvalue* address, size_t count, bool caching, RedisSample* output);

#endif
