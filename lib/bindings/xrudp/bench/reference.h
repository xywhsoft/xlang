#ifndef XL6_XRUDP_REFERENCE_H
#define XL6_XRUDP_REFERENCE_H

#include "xlang_xrudp.h"

typedef struct RudpSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} RudpSample;

void xrudpSampleHeap(RudpSample* sample);
int xrudpSampleReference(size_t count, int scenario, RudpSample* sample);

int xrudpRecoveryReference(size_t count, int scenario, RudpSample* sample);
int xrudpStreamReference(size_t count, int scenario, RudpSample* sample);
int xrudpAddressReference(size_t count, int scenario, RudpSample* sample);
int xrudpCipherReference(size_t count, int scenario, RudpSample* sample);
int xrudpNoiseReference(size_t count, int scenario, RudpSample* sample);
int xrudpHandshakeReference(size_t count, int scenario, RudpSample* sample);
int xrudpSessionReference(size_t count, int scenario, RudpSample* sample);

int xrudpEndpointReference(xrudpendpoint* endpoint, xrudppeer* peer, size_t count, int scenario, RudpSample* sample);

#endif
