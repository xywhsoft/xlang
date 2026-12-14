#ifndef XL6_REDIS_TLS_REFERENCE_H
#define XL6_REDIS_TLS_REFERENCE_H

#include "client_reference.h"

int xredisSampleTls(xvalue* engine, xvalue* resolver, xvalue* addresses, xvalue* context, xvalue* identity,
                    uint16 port, size_t count, bool byHost, bool authenticated, RedisSample* output);

#endif
