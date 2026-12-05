#ifndef XLANG_XHTTP_SERVER_AUTH_REFERENCE_H
#define XLANG_XHTTP_SERVER_AUTH_REFERENCE_H

#include "xlang_xhttp_server.h"

typedef struct XhttpServerAuthMeasurement {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpServerAuthMeasurement;

int xhttpBenchServerBasic(const xhttpserverrequest* request, void* decoded,
    size_t capacity, uint64 iterations, XhttpServerAuthMeasurement* result);
int xhttpBenchServerBearer(const xhttpserverrequest* request, uint64 iterations,
    XhttpServerAuthMeasurement* result);
int xhttpBenchServerDigest(const xhttpserverrequest* request, void* decoded,
    size_t capacity, uint64 iterations, XhttpServerAuthMeasurement* result);
int xhttpBenchReplyChallenge(xhttpreply* reply, xbytesview realm, uint64 iterations,
    XhttpServerAuthMeasurement* result);
int xhttpBenchReplyDigestInfo(xhttpreply* reply, xbytesview nextNonce, uint64 iterations,
    XhttpServerAuthMeasurement* result);

#endif
