#ifndef XL6_XHTTP_SERVER_RELAY_REFERENCE_H
#define XL6_XHTTP_SERVER_RELAY_REFERENCE_H

#include "xlang_http_wire.h"

typedef struct RelaySample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
} RelaySample;

void relayBenchRead(RelaySample*);
void relayBenchNative(xhttpconn*, int, bool, bool, RelaySample*);

#endif
