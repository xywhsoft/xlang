#ifndef XLANG_XHTTP_HEADERS_REFERENCE_H
#define XLANG_XHTTP_HEADERS_REFERENCE_H

#include "xlang_xhttp_headers.h"

typedef struct XhttpHeadersBenchResult {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpHeadersBenchResult;

int xhttpBenchCCold(xbytesview block, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCValue(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);

int xhttpBenchCMimeLookup(uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCMediaParse(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCMediaRange(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCAcceptSelect(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCBodyCopy(xbytesview input, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCBodyNext(xhttpbody* body, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCStreamOpen(uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCStreamWrite(xbytesview payload, bool pinned, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCBodyDeflate(xhttpbody* body, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCBodyDecode(xhttpbody* body, const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCEncodingParse(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCEncodingSelect(const xhttpacceptencoding* state, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCEncodingNext(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCEncodingWrite(const xhttpheaders* headers, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCRequestCreate(xstrview method, xstrview url, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCRequestHeader(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCRequestBody(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCRequestParams(const xhttprequest* source, const xqueryparams* params, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCPlanCreate(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCPlanScalars(const xhttp1requestplan* plan, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCPlanHead(const xhttp1requestplan* plan, bool owned, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCExchangeOpen(const xhttprequest* request, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCExchangeOutput(xhttp1exchange* exchange, bool owned, uint64 iterations, XhttpHeadersBenchResult* result);
int xhttpBenchCExchangeRoundTrip(const xhttprequest* request, xbytesview reply, uint64 iterations, XhttpHeadersBenchResult* result);

#endif
