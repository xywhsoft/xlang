#ifndef XHTTP_AUTH_SCHEMES_REFERENCE_H
#define XHTTP_AUTH_SCHEMES_REFERENCE_H

#include "xlang_xhttp_auth_schemes.h"

typedef struct XhttpAuthSchemesMeasurement {
    double Seconds;
    uint64 Allocations, Reallocations, Checksum;
} XhttpAuthSchemesMeasurement;

int xhttpBenchBasicRead(xbytesview wire, void* decoded, size_t capacity, uint64 iterations,
    XhttpAuthSchemesMeasurement* result);
int xhttpBenchBearerRead(xbytesview wire, uint64 iterations, XhttpAuthSchemesMeasurement* result);
int xhttpBenchBearerChallengeRead(xbytesview wire, void* decoded, size_t capacity,
    uint64 iterations, XhttpAuthSchemesMeasurement* result);
int xhttpBenchBearerChallengeWrite(xbytesview wire, void* decoded, size_t decodedCapacity,
    void* output, size_t outputCapacity, uint64 iterations, XhttpAuthSchemesMeasurement* result);
int xhttpBenchBearerOwned(xbytesview wire, const XL6XhttpAuthSlice* fields, uint64 iterations,
    XhttpAuthSchemesMeasurement* result);

#endif
