#ifndef XLANG_XHTTP_ENCODING_H
#define XLANG_XHTTP_ENCODING_H

#include "xlang_xhttp_headers.h"

static inline int xl6XhttpAcceptEncodingAdd(const xhttpacceptencoding* state, xbytesview value,
    xhttpacceptencoding* output)
{
    *output = *state;
    return xrtHttpAcceptEncodingAdd(output, xl6XhttpBytesAsTextView(value)) ? 1 : 0;
}

static inline int xl6XhttpAcceptEncodingParse(const xhttpheaders* headers, xhttpacceptencoding* output)
{
    return xrtHttpAcceptEncodingParse(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output) ? 1 : 0;
}

static inline xhttpcoding xl6XhttpCodingParse(xbytesview token)
{
    return xrtHttpCodingParse(xl6XhttpBytesAsTextView(token));
}

static inline int xl6XhttpContentEncodingNext(const xhttpheaders* headers, const xhttpcontentencodingcursor* cursor,
    int* status, xhttpcontentencodingcursor* next, xhttpcoding* coding, xbytesview* token)
{
    xhttpcontentencodingitem item = {0};
    *next = *cursor;
    *status = xrtHttpContentEncodingNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), next, &item);
    *coding = item.Coding;
    *token = (xbytesview){(const uint8*)item.Token.Data, item.Token.Size};
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpContentEncodingPlan(const xhttpheaders* headers, xhttpcontentencodingplan* output)
{
    return xrtHttpContentEncodingPlan(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output) ? 1 : 0;
}

static inline int xl6XhttpContentEncodingWrite(const xhttpheaders* headers, void* output, size_t capacity, size_t* size)
{
    return xrtHttpContentEncodingWrite(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output, capacity, size) ? 1 : 0;
}

#endif
