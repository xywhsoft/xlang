#ifndef XL6_XHTTP_SERVER_WIRE_REFERENCE_H
#define XL6_XHTTP_SERVER_WIRE_REFERENCE_H
#include "xlang_http_wire.h"

typedef struct WireHeap {
    uint64 Allocations;
    uint64 Reallocations;
} WireHeap;

void wireBenchHeap(WireHeap*);
int wireSend(xhttpconn*, bool);
int wireCopy(xhttpconn*);

#endif
