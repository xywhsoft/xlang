#ifndef XL6_REDIS_NODES_REFERENCE_H
#define XL6_REDIS_NODES_REFERENCE_H

#include "client_reference.h"

int xredisSampleNodes(xredisreply* reply, xvalue* engine, xvalue* address, size_t count, int scenario, RedisSample* output);

#endif
