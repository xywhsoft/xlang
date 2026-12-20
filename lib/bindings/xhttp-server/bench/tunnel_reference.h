#ifndef XL6_XHTTP_SERVER_TUNNEL_REFERENCE_H
#define XL6_XHTTP_SERVER_TUNNEL_REFERENCE_H
#include "xlang_http_tunnel.h"

typedef struct TunnelHeap {
    uint64 Allocations;
    uint64 Reallocations;
} TunnelHeap;

void tunnelBenchHeap(TunnelHeap*);
bool tunnelBenchPoll(XL6HttpTunnelEvent*, int, int);

#endif
