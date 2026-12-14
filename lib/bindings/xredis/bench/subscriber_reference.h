#ifndef XL6_REDIS_SUBSCRIBER_REFERENCE_H
#define XL6_REDIS_SUBSCRIBER_REFERENCE_H

#include "client_reference.h"

int xredisSampleSubscriber(xvalue* engine, xvalue* address, size_t count, bool info, bool closed, RedisSample* output);

#endif
