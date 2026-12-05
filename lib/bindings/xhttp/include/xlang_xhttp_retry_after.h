#ifndef XLANG_XHTTP_RETRY_AFTER_H
#define XLANG_XHTTP_RETRY_AFTER_H

#include "xlang_xhttp_headers.h"

static inline int xl6XhttpRetryAfterParse(xbytesview value, xhttpretryafter* result)
{
    return xrtHttpRetryAfterParse(xl6XhttpBytesAsTextView(value), result);
}

static inline int xl6XhttpRetryAfterHeaders(const xhttpheaders* headers, xtime now, uint64* delay)
{
    return xrtHttpRetryAfterFields(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), now, delay);
}

static inline int xl6XhttpRetryAfterDelay(const xhttpretryafter* retry, xtime now, uint64* delay)
{
    return xrtHttpRetryAfterDelay(retry, now, delay);
}

static inline int xl6XhttpRetryAfterWrite(const xhttpretryafter* retry, void* output, size_t capacity, size_t* count)
{
    *count = 0;
    if (xrtHttpRetryAfterWrite(retry, output, capacity, count)) return 1;
    if (output && *count > capacity && xrtErrorKind(xrtGetError()) == XERR_RANGE) xrtClearError();
    return 0;
}

static inline int xl6XhttpRetryAfterBuild(const xhttpretryafter* retry, char** data, size_t* count)
{
    *data = xrtHttpRetryAfterBuild(retry, count);
    return *data ? 0 : -1;
}

#endif
