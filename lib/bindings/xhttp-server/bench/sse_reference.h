#ifndef XL6_XHTTP_SERVER_SSE_REFERENCE_H
#define XL6_XHTTP_SERVER_SSE_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct SseHeap {
    uint64 Allocations;
    uint64 Reallocations;
} SseHeap;

void sseBenchHeap(SseHeap*);
bool sseBenchOpen(const xhttpbodystreamconfig*, int);
bool sseBenchSend(xhttpbodystream*, int, int);

#endif
