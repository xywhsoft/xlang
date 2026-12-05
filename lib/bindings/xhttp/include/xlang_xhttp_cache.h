#ifndef XLANG_XHTTP_CACHE_H
#define XLANG_XHTTP_CACHE_H

#include "xlang_xhttp_headers.h"

static inline int xl6XhttpCacheControlAdd(const xhttpcachecontrol* previous, xbytesview text, xhttpcachecontrol* output)
{
    *output = *previous;
    return xrtHttpCacheControlAdd(output, xl6XhttpBytesAsTextView(text));
}

static inline int xl6XhttpCacheControl(const xhttpheaders* headers, xhttpcachecontrol* output)
{
    return xrtHttpCacheControlParse(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output);
}

static inline int xl6XhttpRequestCacheControl(xhttprequest* request, xhttpcachecontrol* output)
{
    return xl6XhttpCacheControl(xrtHttpRequestHeaders(request), output);
}

static inline int xl6XhttpResponseCacheControl(const xhttpresponse* response, xhttpcachecontrol* output)
{
    return xl6XhttpCacheControl(xrtHttpResponseHeaders(response), output);
}

static inline int xl6XhttpCacheNext(const xhttpheaders* headers, const xhttpcachecursor* cursor,
    int* status, xhttpcachecursor* next, uint32* directive, uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpcacheitem item = {0};
    *next = *cursor;
    *status = xrtHttpCacheNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), next, &item);
    *directive = item.Directive;
    *flags = item.Flags;
    *name = (xbytesview){(const uint8*)item.Name.Data, item.Name.Size};
    *value = (xbytesview){(const uint8*)item.Value.Data, item.Value.Size};
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpCacheDeltaParse(xbytesview value, uint64* seconds)
{
    return xrtHttpCacheDeltaParse(xl6XhttpBytesAsTextView(value), seconds);
}

static inline int xl6XhttpCacheDeltaRead(xbytesview name, xbytesview value, xhttpcachedirective directive,
    uint32 flags, uint64* seconds)
{
    const xhttpcacheitem item = {xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value), directive, flags};
    return xrtHttpCacheDeltaRead(&item, seconds);
}

static inline int xl6XhttpCacheTime(const xhttpheaders* headers, xhttpcachetime* output)
{
    return xrtHttpCacheTimeParse(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output);
}

static inline int xl6XhttpResponseCacheTime(const xhttpresponse* response, xhttpcachetime* output)
{
    return xl6XhttpCacheTime(xrtHttpResponseHeaders(response), output);
}

static inline int xl6XhttpCacheCurrentAge(const xhttpcachetime* metadata,
    xtime responseTime, double requestClock, double responseClock, double nowClock, xhttpcacheage* output)
{
    return xrtHttpCacheCurrentAge(metadata, responseTime, requestClock, responseClock, nowClock, output);
}

static inline int xl6XhttpCacheFreshness(const xhttpcachecontrol* control,
    const xhttpcachetime* metadata, xtime responseTime, bool shared, xhttpcachefreshness* output)
{
    return xrtHttpCacheFreshness(control, metadata, responseTime, shared, output);
}

#endif
