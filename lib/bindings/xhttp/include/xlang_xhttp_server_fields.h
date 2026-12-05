#ifndef XLANG_XHTTP_SERVER_FIELDS_H
#define XLANG_XHTTP_SERVER_FIELDS_H

#include "xlang_xhttp_server_auth.h"
#include <string.h>

typedef struct XL6XhttpServerCookies XL6XhttpServerCookies;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpServerCookiesPolicy;
int xl6XhttpServerCookiesOpen(const xhttpserverrequest* request, XL6XhttpServerCookies** output);
void xl6XhttpServerCookiesDrop(XL6XhttpServerCookies* cookies);
size_t xl6XhttpServerCookiesCount(const XL6XhttpServerCookies* cookies);
int xl6XhttpServerCookiesAt(const XL6XhttpServerCookies* cookies, size_t index, xbytesview* name, xbytesview* value);

typedef struct XL6XhttpServerContentType {
    XL6XhttpAuthSlice Type, Subtype, Parameters;
} XL6XhttpServerContentType;

static inline size_t xl6XhttpServerParamOffsetSize(void)
{
    return sizeof(size_t);
}

static inline void xl6XhttpServerReadParamOffset(const void* storage, size_t capacity, size_t* offset)
{
    *offset = 0;
    if (!storage || capacity < sizeof(*offset)) {
        xrtSetErrorKind(XERR_RANGE);
        return;
    }
    memcpy(offset, storage, sizeof(*offset));
}

#define XL6_XHTTP_SERVER_PARAMS(Name) \
static inline int xl6XhttpServerRequest##Name(const xhttpserverrequest* request, const xqueryparamsconfig* config, \
    void* offset, size_t capacity, xqueryparams** output) \
{ \
    *output = NULL; \
    if (offset && capacity < sizeof(size_t)) { \
        xrtSetErrorKind(XERR_RANGE); \
        return -1; \
    } \
    *output = xrtHttpServerRequest##Name(request, config, offset); \
    return *output ? 0 : -1; \
}

XL6_XHTTP_SERVER_PARAMS(QueryParams)
XL6_XHTTP_SERVER_PARAMS(Form)
#undef XL6_XHTTP_SERVER_PARAMS

static inline int xl6XhttpServerRequestCookieCount(const xhttpserverrequest* request, size_t* count)
{
    return xrtHttpServerRequestCookies(request, NULL, 0, count) ? 0 : -1;
}

static inline int xl6XhttpServerRequestCookie(const xhttpserverrequest* request, xbytesview search, int* status,
    xbytesview* name, xbytesview* value)
{
    xcookiepair pair = {0};
    *status = xrtHttpServerRequestCookie(request, xl6XhttpBytesAsTextView(search), &pair);
    *name = xl6XhttpAuthOptionalBytes(pair.Name);
    *value = xl6XhttpAuthOptionalBytes(pair.Value);
    return *status == XCOOKIE_NEXT_ERROR ? -1 : 0;
}

static inline int xl6XhttpServerRequestContentType(const xhttpserverrequest* request, int* status,
    XL6XhttpServerContentType* output)
{
    xmediatype media = {0};
    *status = xrtHttpServerRequestContentType(request, &media);
    *output = (XL6XhttpServerContentType){0};
    if (*status != XHTTP_NEXT_ITEM) return *status == XHTTP_NEXT_ERROR ? -1 : 0;
    const xstrview wire = xl6XhttpServerFieldValue(request, XRT_STR_LITERAL("Content-Type"));
    *output = (XL6XhttpServerContentType){
        .Type = xl6XhttpAuthSlice(media.Type, wire.Data, wire.Size),
        .Subtype = xl6XhttpAuthSlice(media.Subtype, wire.Data, wire.Size),
        .Parameters = xl6XhttpAuthSlice(media.Parameters, wire.Data, wire.Size)
    };
    return 0;
}

static inline void xl6XhttpServerRequestContentTypeBytes(const xhttpserverrequest* request,
    const XL6XhttpAuthSlice* slice, xbytesview* output)
{
    const xstrview wire = slice->Present ? xl6XhttpServerFieldValue(request, XRT_STR_LITERAL("Content-Type")) : (xstrview){0};
    xl6XhttpAuthSliceBytes(wire.Data, wire.Size, slice, output);
}

#endif
