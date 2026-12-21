#ifndef XL6_XHTTP_SERVICE_REFERENCE_H
#define XL6_XHTTP_SERVICE_REFERENCE_H

#include "xlang_xhttp_server_runtime.h"

typedef struct ServiceHeap {
    uint64 Allocations;
    uint64 Reallocations;
} ServiceHeap;

void xhttpServiceBenchHeap(ServiceHeap* output);
bool xhttpServiceBenchPrepareList(void);
uint64 xhttpServiceBenchListen(int count);
uint64 xhttpServiceBenchList(int count, int width);
void* xhttpServiceBenchStart(xvalue* engine);
void* xhttpServiceBenchStartRouter(xvalue* engine);
void* xhttpServiceBenchStartStream(xvalue* engine, bool copy, bool pause);
void* xhttpServiceBenchStartRouterTls(xvalue* engine, xvalue* context);
void* xhttpServiceBenchStartTls(xvalue* engine, xvalue* context);
uint16 xhttpServiceBenchPort(void* server);
bool xhttpServiceBenchStop(void* server);

#endif
