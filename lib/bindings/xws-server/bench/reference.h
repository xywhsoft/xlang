#ifndef XWS_SERVER_BENCH_REFERENCE_H
#define XWS_SERVER_BENCH_REFERENCE_H

#include "xlang_xws_server.h"

typedef struct UpgradeBenchHeap { uint64 Allocations, Reallocations; } UpgradeBenchHeap;

void xwsServerBenchHeap(UpgradeBenchHeap*);
bool xwsServerBenchRoute(xhttpserverrouter*, bool);
bool xwsServerBenchSubmitFuture(xhttpconn*, const XL6XwsServerConfig*, xstrview);
bool xwsServerBenchTakeFuture(void);
bool xwsServerBenchProtocol(const xwsserverresult*, int);
bool xwsServerBenchRead(const xwsserverresult*, int, bool);
int xwsServerBenchUpgrade(xhttpconn*, const XL6XwsServerConfig*, xstrview);
int xwsServerBenchUpgradeAccept(xhttpconn*, const xhttpserverrequest*, const XL6XwsServerConfig*, xstrview);
bool xwsServerBenchReply(const xhttpserverrequest*, const XL6XwsServerConfig*, xstrview, int);
bool xwsServerBenchNegotiate(const xhttpserverrequest*, const XL6XwsServerConfig*, xstrview, int, bool);

#endif
