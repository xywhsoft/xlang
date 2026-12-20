#ifndef XLANG_XHTTP_DIGEST_SESSION_H
#define XLANG_XHTTP_DIGEST_SESSION_H

#include "xlang_xhttp_digest_policy.h"
#include "xlang_xhttp_request_plan.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpDigestSessionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpDigestExchangePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpDigestPreparedPolicy;

typedef struct XL6XhttpDigestPrepared {
    xhttp1requestplan* Plan;
    xhttpdigestexchange* Exchange;
} XL6XhttpDigestPrepared;

int xl6XhttpDigestCreate(const XL6XhttpDigestChallenge*, const void*, size_t,
    const XL6XhttpDigestChoice*, xbytesview, xbytesview, xbytesview, uint32, xbytesview, xhttpdigestsession**);
bool xl6XhttpDigestUpdate(xhttpdigestsession*, const XL6XhttpDigestChallenge*, const void*, size_t,
    const XL6XhttpDigestChoice*, xbytesview, xbytesview, xbytesview, uint32, xbytesview);
int xl6XhttpDigestPrepare(xhttpdigestsession*, const xhttprequest*, bool, xbytesview,
    uint32, xbytesview, XL6XhttpDigestPrepared**);
void xl6XhttpDigestPreparedDrop(XL6XhttpDigestPrepared*);
int xl6XhttpDigestPreparedPlan(XL6XhttpDigestPrepared*, xhttp1requestplan**);
int xl6XhttpDigestPreparedExchange(XL6XhttpDigestPrepared*, xhttpdigestexchange**);

static inline int xl6XhttpDigestSessionRetain(xhttpdigestsession* session, xhttpdigestsession** output)
{
    *output = xrtHttpDigestSessionRetain(session);
    return *output ? 0 : -1;
}

static inline int xl6XhttpDigestAuthorize(xhttpdigestsession* session, xbytesview method,
    xbytesview target, xbytesview entity, xhttpdigestexchange** output)
{
    *output = xrtHttpDigestSessionAuthorize(session, xl6XhttpBytesAsTextView(method),
        xl6XhttpBytesAsTextView(target), xl6XhttpBytesAsTextView(entity));
    return *output ? 0 : -1;
}

static inline int xl6XhttpDigestExchangeRetain(xhttpdigestexchange* exchange, xhttpdigestexchange** output)
{
    *output = xrtHttpDigestExchangeRetain(exchange);
    return *output ? 0 : -1;
}

static inline int xl6XhttpExchangeWrite(const xhttpdigestexchange* exchange,
    void* data, size_t capacity, size_t* size)
{
    return xrtHttpDigestAuthWrite(xrtHttpDigestExchangeAuth(exchange), data, capacity, size) ? 1 : 0;
}

static inline uint32 xl6XhttpExchangeCount(const xhttpdigestexchange* exchange)
{
    return xrtHttpDigestExchangeAuth(exchange)->NonceCount;
}

static inline xbytesview xl6XhttpExchangeTarget(const xhttpdigestexchange* exchange)
{
    return xl6XhttpPresentBytes(xrtHttpDigestExchangeAuth(exchange)->Uri);
}

static inline bool xl6XhttpInfoBorrow(const XL6XhttpDigestInfo* fields,
    const void* data, size_t size, xhttpdigestinfo* value)
{
    *value = (xhttpdigestinfo){
        .Flags = fields->Flags, .Algorithm = fields->Algorithm, .Qop = fields->Qop, .NonceCount = fields->NonceCount
    };
    return xl6XhttpAuthSliceView(data, size, &fields->NextNonce, &value->NextNonce) &&
        xl6XhttpAuthSliceView(data, size, &fields->Response, &value->Response) &&
        xl6XhttpAuthSliceView(data, size, &fields->Cnonce, &value->Cnonce);
}

static inline int xl6XhttpVerifyInfo(const xhttpdigestexchange* exchange,
    const XL6XhttpDigestInfo* fields, const void* data, size_t size, xbytesview entity)
{
    xhttpdigestinfo info;
    if (!xl6XhttpInfoBorrow(fields, data, size, &info)) return XHTTP_DIGEST_INFO_ERROR;
    const xhttpdigestinfoverification verification = {
        &info, xrtHttpDigestExchangeProof(exchange), xl6XhttpBytesAsTextView(entity)
    };
    return xrtHttpDigestInfoVerify(&verification);
}

static inline int xl6XhttpSessionAccept(xhttpdigestsession* session, const xhttpdigestexchange* exchange,
    const XL6XhttpDigestInfo* fields, const void* data, size_t size, xbytesview entity, xbytesview next)
{
    xhttpdigestinfo info;
    if (!xl6XhttpInfoBorrow(fields, data, size, &info)) return XHTTP_DIGEST_SESSION_ERROR;
    return xrtHttpDigestSessionAccept(session, exchange, &info,
        xl6XhttpBytesAsTextView(entity), xl6XhttpBytesAsTextView(next));
}

static inline int xl6XhttpSessionAcceptResponse(xhttpdigestsession* session, const xhttpdigestexchange* exchange,
    const xhttpresponse* response, bool proxy, xbytesview entity, xbytesview next, int* result)
{
    xhttpdigestsessioncheck check = XHTTP_DIGEST_SESSION_ERROR;
    const xstrview hash = xl6XhttpBytesAsTextView(entity);
    const xstrview cnonce = xl6XhttpBytesAsTextView(next);
    int status = proxy ? xrtHttpResponseProxyDigestSessionAccept(response, session, exchange, hash, cnonce, &check)
        : xrtHttpResponseDigestSessionAccept(response, session, exchange, hash, cnonce, &check);
    *result = status == XHTTP_NEXT_ITEM ? (int)check : XHTTP_DIGEST_SESSION_ERROR;
    return status;
}

#endif
