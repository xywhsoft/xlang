#ifndef XLANG_XHTTP_SERVER_AUTH_H
#define XLANG_XHTTP_SERVER_AUTH_H

#include "xlang_xhttp_auth_schemes.h"
#include "xlang_xhttp_digest.h"

#define XL6_XHTTP_SERVER_AUTH(Name, Native) \
static inline int xl6XhttpServerRequest##Name(const xhttpserverrequest* request, \
    int* status, uint32* kind, xbytesview* scheme, xbytesview* data) \
{ \
    xhttpauth value = {0}; \
    *status = Native(request, &value); \
    xl6XhttpAuthViews(&value, kind, scheme, data); \
    return *status == XHTTP_NEXT_ERROR ? -1 : 0; \
}

XL6_XHTTP_SERVER_AUTH(Auth, xrtHttpServerRequestAuth)
XL6_XHTTP_SERVER_AUTH(ProxyAuth, xrtHttpServerRequestProxyAuth)
#undef XL6_XHTTP_SERVER_AUTH

#define XL6_XHTTP_SERVER_BEARER(Name, Native) \
static inline int xl6XhttpServerRequest##Name(const xhttpserverrequest* request, int* status, xbytesview* token) \
{ \
    xstrview value = {0}; \
    *status = Native(request, &value); \
    *token = xl6XhttpAuthOptionalBytes(value); \
    return *status == XHTTP_NEXT_ERROR ? -1 : 0; \
}

XL6_XHTTP_SERVER_BEARER(BearerAuth, xrtHttpServerRequestBearerAuth)
XL6_XHTTP_SERVER_BEARER(ProxyBearerAuth, xrtHttpServerRequestProxyBearerAuth)
#undef XL6_XHTTP_SERVER_BEARER

/* The opt-in short-buffer result retains the native status and required size.
 * Other failures keep their original diagnostic on the checked error path. */
static inline int xl6XhttpServerAuthDecodeStatus(xhttpnext status, bool reportShortBuffer,
    size_t capacity, size_t size)
{
    if (status != XHTTP_NEXT_ERROR) return 0;
    if (!reportShortBuffer || size <= capacity || xrtErrorKind(xrtGetError()) != XERR_RANGE) return -1;
    xrtClearError();
    return 0;
}

#define XL6_XHTTP_SERVER_BASIC(Name, Native) \
static inline int xl6XhttpServerRequest##Name(const xhttpserverrequest* request, void* decoded, \
    size_t capacity, bool reportShortBuffer, int* status, size_t* size, XL6XhttpBasicCredentials* fields) \
{ \
    xhttpbasicauth value = {0}; \
    *size = 0; \
    *status = Native(request, decoded, capacity, size, &value); \
    *fields = *status == XHTTP_NEXT_ITEM \
        ? xl6XhttpBasicCredentialsView(&value, decoded, *size) : (XL6XhttpBasicCredentials){0}; \
    return xl6XhttpServerAuthDecodeStatus(*status, reportShortBuffer, capacity, *size); \
}

XL6_XHTTP_SERVER_BASIC(BasicAuth, xrtHttpServerRequestBasicAuth)
XL6_XHTTP_SERVER_BASIC(ProxyBasicAuth, xrtHttpServerRequestProxyBasicAuth)
#undef XL6_XHTTP_SERVER_BASIC

static inline xstrview xl6XhttpServerFieldValue(const xhttpserverrequest* request, xstrview name)
{
    const xhttpfield* field = xrtHttpServerRequestHeader(request, name);
    return field ? field->Value : (xstrview){0};
}

#define XL6_XHTTP_SERVER_DIGEST(Name, Native, Field) \
static inline int xl6XhttpServerRequest##Name(const xhttpserverrequest* request, void* decoded, \
    size_t capacity, bool reportShortBuffer, int* status, size_t* size, XL6XhttpDigestCredentials* fields) \
{ \
    xhttpdigestauth value = {0}; \
    *size = 0; \
    *status = Native(request, decoded, capacity, size, &value); \
    const xstrview wire = *status == XHTTP_NEXT_ITEM && value.Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN \
        ? xl6XhttpServerFieldValue(request, XRT_STR_LITERAL(Field)) : (xstrview){0}; \
    *fields = *status == XHTTP_NEXT_ITEM \
        ? xl6XhttpDigestCredentialsView(&value, decoded, *size, wire) : (XL6XhttpDigestCredentials){0}; \
    return xl6XhttpServerAuthDecodeStatus(*status, reportShortBuffer, capacity, *size); \
} \
static inline void xl6XhttpServerRequest##Name##Algorithm(const xhttpserverrequest* request, \
    const XL6XhttpDigestSlice* slice, xbytesview* bytes) \
{ \
    const xstrview wire = slice->Present ? xl6XhttpServerFieldValue(request, XRT_STR_LITERAL(Field)) : (xstrview){0}; \
    xl6XhttpDigestSliceBytes(wire.Data, wire.Size, slice, bytes); \
}

XL6_XHTTP_SERVER_DIGEST(DigestAuth, xrtHttpServerRequestDigestAuth, "Authorization")
XL6_XHTTP_SERVER_DIGEST(ProxyDigestAuth, xrtHttpServerRequestProxyDigestAuth, "Proxy-Authorization")
#undef XL6_XHTTP_SERVER_DIGEST

#define XL6_XHTTP_REPLY_CHALLENGES(Proxy) \
static inline bool xl6XhttpReplyAdd##Proxy##Challenge(xhttpreply* reply, xbytesview scheme, xbytesview data) \
{ \
    return xrtHttpReplyAdd##Proxy##Challenge(reply, xl6XhttpBytesAsTextView(scheme), xl6XhttpBytesAsTextView(data)); \
} \
static inline bool xl6XhttpReplyAdd##Proxy##BasicChallenge(xhttpreply* reply, xbytesview realm, bool utf8) \
{ \
    return xrtHttpReplyAdd##Proxy##BasicChallenge(reply, xl6XhttpBytesAsTextView(realm), utf8); \
}

XL6_XHTTP_REPLY_CHALLENGES()
XL6_XHTTP_REPLY_CHALLENGES(Proxy)
#undef XL6_XHTTP_REPLY_CHALLENGES

#endif
