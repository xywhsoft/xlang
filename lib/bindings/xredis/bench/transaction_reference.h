#ifndef XL6_REDIS_TRANSACTION_REFERENCE_H
#define XL6_REDIS_TRANSACTION_REFERENCE_H

#include "client_reference.h"

int xredisSampleTransaction(xvalue* engine, xvalue* address, size_t count, size_t width,
                            bool watched, RedisSample* output);

#endif
