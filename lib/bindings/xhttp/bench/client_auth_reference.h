#ifndef XHTTP_CLIENT_AUTH_REFERENCE_H
#define XHTTP_CLIENT_AUTH_REFERENCE_H

#include "xlang_xhttp_client_auth.h"

typedef struct XhttpClientAuthMeasurement {
    double Seconds;
    uint64 Allocations, Reallocations, Checksum;
} XhttpClientAuthMeasurement;

int xhttpBenchRequestBearer(xhttprequest* request, xbytesview token, uint64 iterations,
    XhttpClientAuthMeasurement* result);
int xhttpBenchResponseBasic(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result);
int xhttpBenchResponseDigest(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result);
int xhttpBenchResponseName(const xhttpresponse* response, uint64 iterations, XhttpClientAuthMeasurement* result);
int xhttpBenchResponseInfo(const xhttpresponse* response, void* decoded, size_t capacity, uint64 iterations,
    XhttpClientAuthMeasurement* result);

#endif
