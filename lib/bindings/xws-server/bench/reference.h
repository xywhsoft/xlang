#ifndef XWS_SERVER_BENCH_REFERENCE_H
#define XWS_SERVER_BENCH_REFERENCE_H

#include "xlang_xws_server.h"

typedef struct UpgradeBenchHeap { uint64 Allocations, Reallocations; } UpgradeBenchHeap;

void xwsServerBenchHeap(UpgradeBenchHeap*);
int xwsServerBenchUpgrade(xhttpconn*, const XL6XwsServerConfig*, xstrview);

#endif
