#ifndef XL6_XHTTP_CLIENT_REFERENCE_H
#define XL6_XHTTP_CLIENT_REFERENCE_H

#include "xlang_http_client_api.h"

typedef struct XhttpClientMeasurement {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpClientMeasurement;

int xhttpClientBenchOpen(xvalue* engine, uint64 iterations, XhttpClientMeasurement* output);
int xhttpClientBenchOpenTls(xvalue* engine, xvalue* context, uint64 iterations, XhttpClientMeasurement* output);
int xhttpClientBenchStats(const xhttpclient* client, uint64 iterations, XhttpClientMeasurement* output);
int xhttpClientBenchResult(const xfuture* future, uint64 iterations, XhttpClientMeasurement* output);
int xhttpClientBenchRetry(xhttpclient* client, xstrview url, uint64 iterations, XhttpClientMeasurement* output);

#endif
