#ifndef XL6_REDIS_DIAL_REFERENCE_H
#define XL6_REDIS_DIAL_REFERENCE_H

#include "client_reference.h"

int xredisSampleDial(xvalue* engine, xvalue* resolver, xvalue* addresses,
                     uint16 port, size_t count, bool byHost, RedisSample* output);

#endif
