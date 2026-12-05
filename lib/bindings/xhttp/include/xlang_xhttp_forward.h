#ifndef XLANG_XHTTP_FORWARD_H
#define XLANG_XHTTP_FORWARD_H

#include "xlang_xhttp_headers.h"

static inline bool xl6XhttpHopFieldKnown(xbytesview name)
{
    return xrtHttpHopFieldKnown(xl6XhttpBytesAsTextView(name));
}

static inline int xl6XhttpHopField(const xhttpheaders* headers, xbytesview name)
{
    return xrtHttpHopField(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), xl6XhttpBytesAsTextView(name));
}

static inline int xl6XhttpMaxForwardsParse(xbytesview text, uint64* forwards)
{
    return xrtHttpMaxForwardsParse(xl6XhttpBytesAsTextView(text), forwards);
}

static inline int xl6XhttpMaxForwardsUpdate(xbytesview text, uint64 maximum, uint64* next)
{
    return xrtHttpMaxForwardsUpdate(xl6XhttpBytesAsTextView(text), maximum, next);
}

static inline int xl6XhttpMaxForwardsWrite(uint64 forwards, void* output, size_t capacity, size_t* size)
{
    return xrtHttpMaxForwardsWrite(forwards, output, capacity, size);
}

#endif
