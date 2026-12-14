#ifndef XL6_XREDIS_BENCH_REFERENCE_H
#define XL6_XREDIS_BENCH_REFERENCE_H

#include "xlang_xredis.h"

typedef struct RedisHeap {
    uint64 Allocations;
    uint64 Reallocations;
} RedisHeap;

void xredisBenchHeap(RedisHeap* output);
double xredisBenchRun(void* buffer, size_t capacity, bool write, size_t count);
double xredisBenchEvents(xbytesview input, size_t count);
double xredisBenchReplies(xbytesview input, size_t count);
double xredisBenchGet(const xredisreply* reply, size_t count);
double xredisBenchSubscribe(void* buffer, size_t capacity, size_t count);
double xredisBenchMessage(const xredisreply* reply, size_t count);
double xredisBenchPong(const xredisreply* reply, size_t count);

#endif
