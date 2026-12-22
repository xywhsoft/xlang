#ifndef XWS_PAYLOAD_REFERENCE_H
#define XWS_PAYLOAD_REFERENCE_H

#include "xlang_xws_connection.h"

typedef struct XwsPayloadHeap {
    uint64 Allocations;
    uint64 Reallocations;
} XwsPayloadHeap;

typedef struct XwsPayloadSample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
} XwsPayloadSample;

void xwsPayloadHeap(XwsPayloadHeap*);
int xwsPayloadSample(xwsconn*, xbytesview, int64, XwsPayloadSample*);
bool xwsCloseBatch(const xwsconn*, int64);

#endif
