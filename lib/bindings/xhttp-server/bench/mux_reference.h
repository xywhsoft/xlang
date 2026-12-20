#ifndef XL6_HTTP_MUX_REFERENCE_H
#define XL6_HTTP_MUX_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct MuxHeap {
    uint64 Allocations;
    uint64 Reallocations;
} MuxHeap;

void muxBenchHeap(MuxHeap*);
bool muxBenchRead(xhttpservermux*, int, int);

#endif
