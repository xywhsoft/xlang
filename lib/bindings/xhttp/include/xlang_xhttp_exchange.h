#ifndef XLANG_XHTTP_EXCHANGE_H
#define XLANG_XHTTP_EXCHANGE_H

#include "xlang_xhttp_request_plan.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpExchangePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpResponsePolicy;

int xl6XhttpExchangeOpen(const xhttprequest*, const xhttp1exchangeconfig*, xhttp1exchange**);
int xl6XhttpExchangeOpenForm(const xhttprequest*, xhttp1targetform, const xhttp1exchangeconfig*, xhttp1exchange**);
int xl6XhttpExchangeOpenTarget(const xhttprequest*, xhttp1targetform, xbytesview,
    const xhttp1exchangeconfig*, xhttp1exchange**);

static inline int xl6XhttpExchangeOutput(xhttp1exchange* exchange, size_t maxBytes, int* status, xbytesview* data)
{
    *status = xrtHttp1ExchangeOutput(exchange, maxBytes, data);
    return *status == XHTTP1_OUTPUT_ERROR ? -1 : 0;
}

static inline int xl6XhttpExchangeFeed(xhttp1exchange* exchange, xbytesview input, bool end, size_t* accepted)
{
    xhttp1feedstatus status = xrtHttp1ExchangeFeed(exchange, input, end, accepted);
    /* Deliver Accepted even on a protocol failure. Exchange retains the original error. */
    if (status == XHTTP1_FEED_ERROR) xrtClearError();
    return status;
}

static inline bool xl6XhttpExchangeHasResponse(const xhttp1exchange* exchange)
{
    return xrtHttp1ExchangeResponse(exchange) != NULL;
}

static inline bool xl6XhttpExchangeHasError(const xhttp1exchange* exchange)
{
    return xrtHttp1ExchangeError(exchange) != NULL;
}

static inline int32 xl6XhttpExchangeErrorCode(const xhttp1exchange* exchange)
{
    return xrtErrorCode(xrtHttp1ExchangeError(exchange));
}

static inline bool xl6XhttpExchangeRaiseCause(const xhttp1exchange* exchange)
{
    const xerror* cause = xrtHttp1ExchangeError(exchange);
    if (!cause) return true;
    xrtSetError(cause);
    return false;
}

static inline int xl6XhttpExchangeTakeResponse(xhttp1exchange* exchange, xhttpresponse** output)
{
    *output = xrtHttp1ExchangeTakeResponse(exchange);
    return *output ? 0 : -1;
}

static inline int xl6XhttpExchangeOutputWait(xhttp1exchange* exchange, xfuture** output)
{
    *output = xrtHttp1ExchangeOutputWait(exchange);
    return *output ? 0 : -1;
}

static inline xbytesview xl6XhttpResponseHeaderValue(const xhttpresponse* response, xstrview name)
{
    const xhttpfield* field = xrtHttpResponseHeader(response, name);
    return field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline xbytesview xl6XhttpResponseTrailerValue(const xhttpresponse* response, xstrview name)
{
    const xhttpfield* field = xrtHttpResponseTrailer(response, name);
    return field ? xl6XhttpPresentBytes(field->Value) : (xbytesview){0};
}

static inline int xl6XhttpResponseHeaderAt(const xhttpresponse* response, size_t index, xbytesview* name, xbytesview* value)
{
    return xl6XhttpRequestFieldViews(xrtHttpResponseHeaderAt(response, index), name, value);
}

static inline int xl6XhttpResponseTrailerAt(const xhttpresponse* response, size_t index, xbytesview* name, xbytesview* value)
{
    return xl6XhttpRequestFieldViews(xrtHttpResponseTrailerAt(response, index), name, value);
}

static inline int xl6XhttpResponseCopyHeaders(const xhttpresponse* response, xhttpheaders** output)
{
    const xhttpheaders* headers = xrtHttpResponseHeaders(response);
    *output = NULL;
    return headers ? xl6XhttpCloneHeaders(headers, output) : 0;
}

static inline int xl6XhttpResponseCopyTrailers(const xhttpresponse* response, xhttpheaders** output)
{
    const xhttpheaders* trailers = xrtHttpResponseTrailers(response);
    *output = NULL;
    return trailers ? xl6XhttpCloneHeaders(trailers, output) : 0;
}

static inline int xl6XhttpResponseHeaderDataAt(const xhttpresponse* response, size_t index,
    xbytesview* name, xbytesview* value)
{
    const xhttpfield* data = xrtHttpResponseHeaderData(response);
    return xl6XhttpRequestFieldViews(data && index < xrtHttpResponseHeaderCount(response) ?
        data + index : NULL, name, value);
}

static inline int xl6XhttpResponseTrailerDataAt(const xhttpresponse* response, size_t index,
    xbytesview* name, xbytesview* value)
{
    const xhttpfield* data = xrtHttpResponseTrailerData(response);
    return xl6XhttpRequestFieldViews(data && index < xrtHttpResponseTrailerCount(response) ?
        data + index : NULL, name, value);
}

typedef struct XL6XhttpResponseInfo {
    uint32 Version;
    uint16 Status;
    size_t Redirects;
} XL6XhttpResponseInfo;

int xl6XhttpBufferedResponse(const XL6XhttpResponseInfo*, const xhttpheaders*, const xhttpheaders*,
    xbytesview, xstrview, xstrview, uint64, xstrview, xhttpresponse**);
int xl6XhttpDeliveredResponse(const XL6XhttpResponseInfo*, const xhttpheaders*, const xhttpheaders*,
    uint64, xstrview, xstrview, uint64, xstrview, xhttpresponse**);
int xl6XhttpResponseValueInto(const xhttpresponse*, size_t, void*, size_t, size_t*);

#endif
