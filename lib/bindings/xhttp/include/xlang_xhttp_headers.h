#ifndef XLANG_XHTTP_HEADERS_H
#define XLANG_XHTTP_HEADERS_H

#include "xlang_xhttp_query.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XhttpHeadersPolicy;

static inline int xl6XhttpCreateHeaders(const xhttpheadersconfig* config, xhttpheaders** output)
{
    *output = xrtHttpHeadersCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCloneHeaders(const xhttpheaders* headers, xhttpheaders** output)
{
    *output = xrtHttpHeadersClone(headers);
    return *output ? 0 : -1;
}

static inline int xl6XhttpParseHeaders(xbytesview block, const xhttpheadersconfig* config, xhttpheaders** output)
{
    *output = xrtHttpHeadersParse(xl6XhttpBytesAsTextView(block), config, NULL);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpHeadersAdd(xhttpheaders* headers, xbytesview name, xbytesview value)
{
    return xrtHttpHeadersAdd(headers, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline bool xl6XhttpHeadersSet(xhttpheaders* headers, xbytesview name, xbytesview value)
{
    return xrtHttpHeadersSet(headers, xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value));
}

static inline int xl6XhttpHeadersAddBlock(xhttpheaders* headers, xbytesview block, size_t* offset)
{
    return xrtHttpHeadersAddBlock(headers, xl6XhttpBytesAsTextView(block), offset);
}

static inline int xl6XhttpHeadersWrite(const xhttpheaders* headers, void* output, size_t capacity, size_t* size)
{
    return xrtHttpHeadersWrite(headers, output, capacity, size);
}

static inline int xl6XhttpHeadersBuild(const xhttpheaders* headers, char** data, size_t* size)
{
    *data = xrtHttpHeadersBuild(headers, size);
    return *data ? 0 : -1;
}

int xl6XhttpHeaderAt(const xhttpheaders*, size_t, int*, xbytesview*, xbytesview*);
int xl6XhttpHeaderNth(const xhttpheaders*, xstrview, size_t, int*, xbytesview*, xbytesview*);
int xl6XhttpHeaderUnique(const xhttpheaders*, xstrview, int*, xbytesview*, xbytesview*);
xbytesview xl6XhttpHeaderFirstValue(const xhttpheaders*, xstrview);

typedef struct XL6XhttpHeaderValues XL6XhttpHeaderValues;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpHeaderValuesPolicy;
int xl6XhttpGetAll(const xhttpheaders*, xstrview, size_t, XL6XhttpHeaderValues**);
int xl6XhttpGetAllValues(const xhttpheaders*, xstrview, XL6XhttpHeaderValues**);
void xl6XhttpValuesDrop(XL6XhttpHeaderValues*);
size_t xl6XhttpValuesCount(const XL6XhttpHeaderValues*);
size_t xl6XhttpValuesTotal(const XL6XhttpHeaderValues*);
xbytesview xl6XhttpValuesAt(const XL6XhttpHeaderValues*, size_t);

#endif
