#ifndef XL6_XRPC_REFERENCE_H
#define XL6_XRPC_REFERENCE_H

#include "xlang_xrpc.h"

typedef struct RpcSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} RpcSample;

void xrpcSampleHeap(RpcSample* sample);
int xrpcSampleReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleReceiveReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleEncodeReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleMethodsReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleDispatchReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleCallReference(size_t count, int scenario, RpcSample* sample);
int xrpcSampleDuplexReference(size_t count, int scenario, RpcSample* sample);

#endif
