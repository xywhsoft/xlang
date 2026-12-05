#ifndef XLANG_XHTTP_VARY_H
#define XLANG_XHTTP_VARY_H

#include "xlang_xhttp_headers.h"

static inline int xl6XhttpVaryPlan(const xhttpheaders* headers, xhttpvaryplan* output)
{
    return xrtHttpVaryPlan(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output);
}

static inline int xl6XhttpVaryNext(const xhttpheaders* headers, const xhttpvarycursor* cursor,
    int* status, xhttpvarycursor* next, bool* wildcard, xbytesview* name)
{
    xhttpvaryitem item = {0};
    *next = *cursor;
    *status = xrtHttpVaryNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), next, &item);
    *wildcard = item.Wildcard;
    *name = (xbytesview){(const uint8*)item.Name.Data, item.Name.Size};
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpVaryFind(const xhttpheaders* headers, xbytesview wanted, int* status, xbytesview* name)
{
    xhttpvaryitem item = {0};
    *status = xrtHttpVaryFind(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        xl6XhttpBytesAsTextView(wanted), &item);
    *name = (xbytesview){(const uint8*)item.Name.Data, item.Name.Size};
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpVaryWrite(const xhttpheaders* headers, void* output, size_t capacity, size_t* size)
{
    return xrtHttpVaryWrite(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), output, capacity, size);
}

#endif
