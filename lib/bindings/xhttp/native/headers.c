#include "xlang_xhttp_headers.h"
#include <string.h>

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

/* Views returned by GetAll expire on the next mutation. Pack the selected
 * bytes alongside the descriptors so the result can outlive the collection. */
struct XL6XhttpHeaderValues {
    size_t total;
    size_t count;
    xstrview values[];
};

static XL6XhttpHeaderValues* snapshotValues(const xstrview* views, size_t count, size_t total)
{
    if (count > (SIZE_MAX - sizeof(XL6XhttpHeaderValues)) / sizeof(xstrview)) return NULL;
    size_t bytes = sizeof(XL6XhttpHeaderValues) + count * sizeof(xstrview);
    for (size_t i = 0; i < count; ++i) {
        if (views[i].Size > SIZE_MAX - bytes) return NULL;
        bytes += views[i].Size;
    }
    XL6XhttpHeaderValues* owner = xrtMalloc(bytes);
    if (!owner) return NULL;
    owner->total = total;
    owner->count = count;
    char* cursor = (char*)(owner->values + count);
    for (size_t i = 0; i < count; ++i) {
        size_t size = views[i].Size;
        if (size) memcpy(cursor, views[i].Data, size);
        owner->values[i] = (xstrview){cursor, size};
        cursor += size;
    }
    return owner;
}

int xl6XhttpGetAll(const xhttpheaders* headers, xstrview name, size_t limit, XL6XhttpHeaderValues** output)
{
    xstrview local[8];
    xstrview* views = local;
    size_t capacity = limit < 8 ? limit : 8;
    *output = NULL;
    size_t total = xrtHttpHeadersGetAll(headers, name, capacity ? local : NULL, capacity);
    if (!total && xrtGetError()) return -1;
    size_t count = limit < total ? limit : total;
    if (count > capacity) {
        if (count > SIZE_MAX / sizeof(*views)) return -1;
        views = xrtMalloc(count * sizeof(*views));
        if (!views) return -1;
        if (xrtHttpHeadersGetAll(headers, name, views, count) != total) {
            xrtFree(views);
            return -1;
        }
    }
    *output = snapshotValues(views, count, total);
    if (views != local) xrtFree(views);
    return *output ? 0 : -1;
}

int xl6XhttpGetAllValues(const xhttpheaders* headers, xstrview name, XL6XhttpHeaderValues** output)
{
    return xl6XhttpGetAll(headers, name, SIZE_MAX, output);
}

size_t xl6XhttpValuesCount(const XL6XhttpHeaderValues* values) { return values->count; }
size_t xl6XhttpValuesTotal(const XL6XhttpHeaderValues* values) { return values->total; }

xbytesview xl6XhttpValuesAt(const XL6XhttpHeaderValues* values, size_t index)
{
    return index < values->count ? fieldBytes(values->values[index]) : (xbytesview){0};
}

void xl6XhttpValuesDrop(XL6XhttpHeaderValues* values) { xrtFree(values); }

static bool destroyHeaderValues(void* raw)
{
    xl6XhttpValuesDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpHeaderValuesPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.header-values",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyHeaderValues
};
