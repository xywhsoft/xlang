#ifndef XHTTP_SERVER_CORE_REFERENCE_H
#define XHTTP_SERVER_CORE_REFERENCE_H

#include "xlang_xhttp_server.h"

typedef struct XhttpServerCoreMeasurement {
    double Seconds;
    uint64 Allocations, Reallocations, Checksum;
} XhttpServerCoreMeasurement;

int xhttpBenchServerFeed(xbytesview input, uint64 iterations, XhttpServerCoreMeasurement* result);
int xhttpBenchServerTarget(const xhttpserverrequest* request, uint64 iterations, XhttpServerCoreMeasurement* result);
int xhttpBenchServerAuthority(const xhttpserverrequest* request, uint64 iterations, XhttpServerCoreMeasurement* result);
int xhttpBenchReplyFields(const xhttpreply* reply, uint64 iterations, XhttpServerCoreMeasurement* result);
int xhttpBenchServerFreeze(const xhttpserverrequest* request, const xhttpreply* reply,
    uint64 iterations, XhttpServerCoreMeasurement* result);
int xhttpBenchServerOutput(xhttp1serverresponse* response, size_t limit, uint64 iterations,
    XhttpServerCoreMeasurement* result);

#endif
