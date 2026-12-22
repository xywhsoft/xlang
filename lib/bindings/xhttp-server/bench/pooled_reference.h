#ifndef XL6_HTTP_POOLED_REFERENCE_H
#define XL6_HTTP_POOLED_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct PooledSample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
} PooledSample;

void pooledSnapshot(PooledSample*);
void pooledRead(const char*, const xhttpserverrequest*, bool, bool, int, PooledSample*, PooledSample*);
bool pooledReadReady(const xfuture*, bool, int);
#define pooledReadStatus pooledReadReady
#define pooledReadSize pooledReadReady
#endif
