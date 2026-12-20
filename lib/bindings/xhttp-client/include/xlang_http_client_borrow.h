#ifndef XLANG_HTTP_CLIENT_BORROW_H
#define XLANG_HTTP_CLIENT_BORROW_H

#include "xlang_http_client_api.h"

typedef bool (*XL6XhttpEngineVisit)(const xnetengine*, void*);
typedef bool (*XL6XhttpWorkerVisit)(const xnetworker*, void*);
typedef bool (*XL6XhttpTcpVisit)(const xnetstream*, void*);
typedef bool (*XL6XhttpTlsVisit)(const xtlsstream*, void*);

static inline bool xl6XhttpVisitEngine(xhttpclient* client, XL6XhttpEngineVisit visit, void* data)
{
    const xnetengine* engine = xrtHttpClientEngine(client);
    return engine && visit(engine, data);
}

static inline bool xl6XhttpVisitWorker(xhttpcall* call, XL6XhttpWorkerVisit visit, void* data)
{
    const xnetworker* worker = xrtHttpCallWorker(call);
    return worker && visit(worker, data);
}

static inline int xl6XhttpReadEngine(const xnetengine* engine, xnetenginestats* stats)
{
    return xrtNetEngineStats(engine, stats);
}

static inline int xl6XhttpReadWorker(const xnetworker* worker, xnetworkerstats* stats)
{
    return xrtNetWorkerStats(worker, stats);
}

/* A callback may reenter a retained result and take its transport. A short
 * native reference keeps the inspected stream alive even then. */
static inline bool xl6XhttpVisitTcp(xhttpresult* result, XL6XhttpTcpVisit visit, void* data)
{
    xnetstream* stream = xrtHttpResultTcp(result);
    if (!stream || !xrtNetStreamRef(stream)) return false;
    bool accepted = visit(stream, data);
    xrtNetStreamDestroy(stream);
    return accepted;
}

static inline bool xl6XhttpVisitTls(xhttpresult* result, XL6XhttpTlsVisit visit, void* data)
{
    xtlsstream* stream = xrtHttpResultTls(result);
    if (!stream || !xrtTlsStreamRef(stream)) return false;
    bool accepted = visit(stream, data);
    xrtTlsStreamDestroy(stream);
    return accepted;
}

/* The response has no retain operation. Never cache its address across
 * user code. A take through an alias makes this view empty immediately. */
typedef struct XL6XhttpResponseBorrow {
    const xhttpresult* Result;
} XL6XhttpResponseBorrow;

typedef bool (*XL6XhttpResponseVisit)(const XL6XhttpResponseBorrow*, void*);

static inline bool xl6XhttpVisitResponse(xhttpresult* result, XL6XhttpResponseVisit visit, void* data)
{
    XL6XhttpResponseBorrow view = {result};
    return xrtHttpResultResponse(result) && visit(&view, data);
}

static inline bool xl6XhttpBorrowPresent(const XL6XhttpResponseBorrow* view)
{
    return xrtHttpResultResponse(view->Result) != NULL;
}

static inline uint16 xl6XhttpBorrowStatus(const XL6XhttpResponseBorrow* view)
{
    const xhttpresponse* response = xrtHttpResultResponse(view->Result);
    return response ? xrtHttpResponseStatus(response) : 0;
}

static inline uint32 xl6XhttpBorrowVersion(const XL6XhttpResponseBorrow* view)
{
    const xhttpresponse* response = xrtHttpResultResponse(view->Result);
    return response ? xrtHttpResponseVersion(response) : 0;
}

static inline xstrview xl6XhttpBorrowReason(const XL6XhttpResponseBorrow* view)
{
    const xhttpresponse* response = xrtHttpResultResponse(view->Result);
    return response ? xrtHttpResponseReason(response) : (xstrview){0};
}

static inline size_t xl6XhttpBorrowCount(const XL6XhttpResponseBorrow* view)
{
    const xhttpresponse* response = xrtHttpResultResponse(view->Result);
    return response ? xrtHttpResponseHeaderCount(response) : 0;
}

static inline xbytesview xl6XhttpBorrowHeader(const XL6XhttpResponseBorrow* view, xstrview name)
{
    const xhttpresponse* response = xrtHttpResultResponse(view->Result);
    return response ? xl6XhttpResponseHeaderValue(response, name) : (xbytesview){0};
}

#endif
