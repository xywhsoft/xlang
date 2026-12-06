#ifndef XWS_CLIENT_CONNECT_REFERENCE_H
#define XWS_CLIENT_CONNECT_REFERENCE_H

#include "xlang_xws_client_runtime.h"

typedef struct WsClientHeap { uint64 Allocations, Reallocations; } WsClientHeap;

void xwsClientBenchHeap(WsClientHeap*);
void* xwsClientBenchOpen(xhttpclient*, xstrview, xstrview);
uint16 xwsClientBenchStatus(void*);
void xwsClientBenchDrop(void*);

#endif
