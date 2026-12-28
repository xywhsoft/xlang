#ifndef XL6_XHTTP_SERVER_RETAINED_REFERENCE_H
#define XL6_XHTTP_SERVER_RETAINED_REFERENCE_H
#include "xlang_http_wire.h"

typedef struct RetainedHeap {
    uint64 Allocations;
    uint64 Reallocations;
} RetainedHeap;

void retainedBenchHeap(RetainedHeap*);
bool retainedBenchStatus(const xhttpconn*, int);
bool retainedBenchPaused(const XL6HttpConnectionSlot*, int);
bool retainedBenchRef(xhttpconn*, int, bool);
bool retainedBenchRequest(const xhttpserverrequest*, int, bool);
bool retainedBenchError(const xhttpconn*, int);
bool retainedBenchHealthy(const xhttpserver*, int);
bool retainedBenchLocal(const xhttpserver*, int);
bool retainedBenchNetwork(xhttpserver*, xnetserver*, int, bool);
bool retainedBenchTransport(xhttpconn*, int, bool);

#endif
