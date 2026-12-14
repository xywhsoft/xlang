#ifndef XL6_REDIS_CLUSTER_REFERENCE_H
#define XL6_REDIS_CLUSTER_REFERENCE_H

#include "client_reference.h"

int xredisSampleCluster(xredisreply* reply, size_t count, int scenario, RedisSample* output);

#endif
