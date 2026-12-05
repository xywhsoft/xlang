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
int xhttpClientBenchSse(xhttpclient* client, xstrview url, uint64 messages, bool copy,
    XhttpClientMeasurement* output);
int xhttpClientBenchCall(xhttpclient* client, const xhttprequest* request, uint64 chunks, bool copy,
    XhttpClientMeasurement* output);
int xhttpClientBenchUpgrade(const xfuture* completed, XhttpClientMeasurement* output);
int xhttpClientBenchPost(xhttpclient* client, xstrview url, xbytesview body, XhttpClientMeasurement* output);

static inline void xhttpClientBenchHeap(XhttpClientMeasurement* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (XhttpClientMeasurement){.Allocations = heap.AllocCount, .Reallocations = heap.ReallocCount};
}

#endif
