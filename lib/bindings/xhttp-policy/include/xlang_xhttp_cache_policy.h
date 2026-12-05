#ifndef XLANG_XHTTP_CACHE_POLICY_H
#define XLANG_XHTTP_CACHE_POLICY_H

#include "xlang_xhttp_cache.h"
#include "xlang_xhttp_policy.h"

static inline bool xl6XhttpCacheMethodDefault(xbytesview method)
{
    return xrtHttpCacheMethodDefault(xl6XhttpBytesAsTextView(method));
}

typedef struct XL6XhttpCacheStoreFacts {
    uint16 Status;
    uint32 Flags;
} XL6XhttpCacheStoreFacts;

static inline int xl6XhttpCacheStoreInputInit(xbytesview method, uint16 status, bool shared,
    XL6XhttpCacheStoreFacts* output)
{
    xhttpcachestoreinput input;
    if (!xrtHttpCacheStoreInputInit(&input, xl6XhttpBytesAsTextView(method), status, shared)) return 0;
    output->Status = input.Status;
    output->Flags = input.Flags;
    return 1;
}

static inline int xl6XhttpCacheStorePlan(const xhttpcachecontrol* request, const xhttpcachecontrol* response,
    const xhttpcachetime* metadata, xbytesview method, const XL6XhttpCacheStoreFacts* facts,
    xhttpcachestoreplan* output)
{
    const xhttpcachestoreinput input = {xl6XhttpBytesAsTextView(method), facts->Status, facts->Flags};
    return xrtHttpCacheStorePlan(request, response, metadata, &input, output) != XHTTP_CACHE_STORE_ERROR;
}

static inline int xl6XhttpCacheUseInputInit(xhttpcacheuseinput* input, uint16 status, bool shared)
{
    return xrtHttpCacheUseInputInit(input, status, shared);
}

static inline int xl6XhttpCacheUsePlan(const xhttpcachecontrol* request, const xhttpcachecontrol* response,
    const xhttpcacheage* age, const xhttpcachefreshness* freshness, const xhttpcacheuseinput* input,
    xhttpcacheuseplan* output)
{
    return xrtHttpCacheUsePlan(request, response, age, freshness, input, output) != XHTTP_CACHE_USE_ERROR;
}

#endif
