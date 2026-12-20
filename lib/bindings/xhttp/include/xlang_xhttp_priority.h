#ifndef XLANG_XHTTP_PRIORITY_H
#define XLANG_XHTTP_PRIORITY_H

#include "xlang_xhttp_headers.h"

static inline int xl6XhttpPriorityParse(xbytesview text, xhttppriority* out)
{
    return xrtHttpPriorityValueParse(xl6XhttpBytesAsTextView(text), out);
}

static inline int xl6XhttpPriorityHeaders(const xhttpheaders* headers, xhttppriority* out)
{
    return xrtHttpPriorityParse(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), out);
}

static inline int xl6XhttpPriorityOverlay(const xhttppriority* base, const xhttppriority* update,
                                          xhttppriority* out)
{
    return xrtHttpPriorityOverlay(base, update, out);
}

static inline int xl6XhttpPriorityWrite(const xhttppriority* value, void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (xrtHttpPriorityWrite(value, output, capacity, size)) return 1;
    if (output && *size > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

#endif
