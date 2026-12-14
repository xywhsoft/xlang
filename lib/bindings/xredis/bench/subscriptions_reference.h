#ifndef XL6_REDIS_SUBSCRIPTIONS_REFERENCE_H
#define XL6_REDIS_SUBSCRIPTIONS_REFERENCE_H

#include "client_reference.h"

int xredisSampleSubscriptions(size_t count, bool snapshot, RedisSample* output);
int xredisSampleReplay(xvalue* engine, xvalue* address, size_t count, RedisSample* output);

#endif
