#include "xlang_xhttp_headers.h"

static bool destroyHeaders(void* raw)
{
    xrtHttpHeadersDestroy(raw);
    return true;
}

/* Keep the native collection creator-thread-bound, as for QueryParams. */
const XL6_ForeignViewDescriptorV1 xl6XhttpHeadersPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.headers",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyHeaders
};

static xbytesview fieldBytes(xstrview value)
{
    return (xbytesview){(const uint8*)value.Data, value.Size};
}

static int copyField(const xhttpfield* field, int state, int* status, xbytesview* name, xbytesview* value)
{
    *status = state;
    *name = field ? fieldBytes(field->Name) : (xbytesview){0};
    *value = field ? fieldBytes(field->Value) : (xbytesview){0};
    return state == XHTTP_NEXT_ERROR ? -1 : 0;
}

int xl6XhttpHeaderAt(const xhttpheaders* headers, size_t index, int* status, xbytesview* name, xbytesview* value)
{
    const xhttpfield* field = xrtHttpHeadersAt(headers, index);
    return copyField(field, field ? XHTTP_NEXT_ITEM : XHTTP_NEXT_END, status, name, value);
}

int xl6XhttpHeaderNth(const xhttpheaders* headers, xstrview search, size_t index,
    int* status, xbytesview* name, xbytesview* value)
{
    const xhttpfield* field = xrtHttpHeadersGetNth(headers, search, index);
    return copyField(field, field ? XHTTP_NEXT_ITEM : XHTTP_NEXT_END, status, name, value);
}

int xl6XhttpHeaderUnique(const xhttpheaders* headers, xstrview search, int* status, xbytesview* name, xbytesview* value)
{
    const xhttpfield* field = NULL;
    xhttpnext step = xrtHttpHeadersGetUnique(headers, search, &field);
    return copyField(field, step, status, name, value);
}

xbytesview xl6XhttpHeaderFirstValue(const xhttpheaders* headers, xstrview name)
{
    const xhttpfield* field = xrtHttpHeadersGet(headers, name);
    return field ? fieldBytes(field->Value) : (xbytesview){0};
}
