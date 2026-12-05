#ifndef XLANG_XHTTP_CLIENT_AUTH_H
#define XLANG_XHTTP_CLIENT_AUTH_H

#include "xlang_xhttp_auth_schemes.h"
#include "xlang_xhttp_digest.h"

static inline bool xl6XhttpRequestSetAuth(xhttprequest* request, xbytesview scheme, xbytesview data)
{
    return xrtHttpRequestSetAuth(request, xl6XhttpBytesAsTextView(scheme), xl6XhttpBytesAsTextView(data));
}

static inline bool xl6XhttpRequestSetProxyAuth(xhttprequest* request, xbytesview scheme, xbytesview data)
{
    return xrtHttpRequestSetProxyAuth(request, xl6XhttpBytesAsTextView(scheme), xl6XhttpBytesAsTextView(data));
}

static inline bool xl6XhttpRequestSetBasicAuth(xhttprequest* request, xbytesview user, xbytesview password)
{
    return xrtHttpRequestSetBasicAuth(request, xl6XhttpBytesAsTextView(user), xl6XhttpBytesAsTextView(password));
}

static inline bool xl6XhttpRequestSetProxyBasicAuth(xhttprequest* request, xbytesview user, xbytesview password)
{
    return xrtHttpRequestSetProxyBasicAuth(request, xl6XhttpBytesAsTextView(user), xl6XhttpBytesAsTextView(password));
}

static inline bool xl6XhttpRequestSetBearerAuth(xhttprequest* request, xbytesview token)
{
    return xrtHttpRequestSetBearerAuth(request, xl6XhttpBytesAsTextView(token));
}

static inline bool xl6XhttpRequestSetProxyBearerAuth(xhttprequest* request, xbytesview token)
{
    return xrtHttpRequestSetProxyBearerAuth(request, xl6XhttpBytesAsTextView(token));
}

#define XL6_XHTTP_REQUEST_DIGEST_AUTH(Name, Native) \
static inline bool xl6XhttpRequest##Name(xhttprequest* request, uint32 flags, uint32 algorithm, \
    uint32 qop, uint32 nonceCount, xbytesview username, xbytesview realm, xbytesview nonce, \
    xbytesview uri, xbytesview cnonce, xbytesview response, xbytesview language, \
    xbytesview opaque, xbytesview algorithmName) \
{ \
    const xhttpdigestauth value = xl6XhttpDigestAuthInput(flags, algorithm, qop, nonceCount, \
        username, realm, nonce, uri, cnonce, response, language, opaque, algorithmName); \
    return Native(request, &value); \
} \
static inline bool xl6XhttpRequest##Name##From(xhttprequest* request, \
    const XL6XhttpDigestCredentials* fields, const void* decoded, size_t decodedSize, xbytesview wire) \
{ \
    xhttpdigestauth value; \
    return xl6XhttpDigestAuthBorrow(fields, decoded, decodedSize, wire, &value) && Native(request, &value); \
}

XL6_XHTTP_REQUEST_DIGEST_AUTH(SetDigestAuth, xrtHttpRequestSetDigestAuth)
XL6_XHTTP_REQUEST_DIGEST_AUTH(SetProxyDigestAuth, xrtHttpRequestSetProxyDigestAuth)
#undef XL6_XHTTP_REQUEST_DIGEST_AUTH

#define XL6_XHTTP_RESPONSE_AUTH_NEXT(Name, Native) \
static inline int xl6XhttpResponse##Name(const xhttpresponse* response, const xhttpauthcursor* cursor, \
    int* status, xhttpauthcursor* next, uint32* kind, xbytesview* scheme, xbytesview* data) \
{ \
    *next = *cursor; \
    xhttpauth value = {0}; \
    *status = Native(response, next, &value); \
    xl6XhttpAuthViews(&value, kind, scheme, data); \
    return *status == XHTTP_NEXT_ERROR ? -1 : 0; \
}

XL6_XHTTP_RESPONSE_AUTH_NEXT(ChallengeNext, xrtHttpResponseChallengeNext)
XL6_XHTTP_RESPONSE_AUTH_NEXT(ProxyChallengeNext, xrtHttpResponseProxyChallengeNext)
#undef XL6_XHTTP_RESPONSE_AUTH_NEXT

#define XL6_XHTTP_RESPONSE_CHALLENGE_NEXT(Name, Native, Raw, View, Project) \
static inline int xl6XhttpResponse##Name(const xhttpresponse* response, const xhttpauthcursor* cursor, \
    void* decoded, size_t capacity, xhttpauthcursor* next, size_t* size, View* fields) \
{ \
    *next = *cursor; \
    Raw raw; \
    xhttpnext status = Native(response, next, decoded, capacity, size, &raw); \
    *fields = status == XHTTP_NEXT_ITEM ? Project(&raw, decoded, *size) : (View){0}; \
    return status; \
}

XL6_XHTTP_RESPONSE_CHALLENGE_NEXT(BasicChallengeNext, xrtHttpResponseBasicChallengeNext,
    xhttpbasicchallenge, XL6XhttpBasicChallenge, xl6XhttpBasicChallengeView)
XL6_XHTTP_RESPONSE_CHALLENGE_NEXT(ProxyBasicChallengeNext, xrtHttpResponseProxyBasicChallengeNext,
    xhttpbasicchallenge, XL6XhttpBasicChallenge, xl6XhttpBasicChallengeView)
XL6_XHTTP_RESPONSE_CHALLENGE_NEXT(BearerChallengeNext, xrtHttpResponseBearerChallengeNext,
    xhttpbearerchallenge, XL6XhttpBearerChallenge, xl6XhttpBearerChallengeView)
XL6_XHTTP_RESPONSE_CHALLENGE_NEXT(ProxyBearerChallengeNext, xrtHttpResponseProxyBearerChallengeNext,
    xhttpbearerchallenge, XL6XhttpBearerChallenge, xl6XhttpBearerChallengeView)
#undef XL6_XHTTP_RESPONSE_CHALLENGE_NEXT

typedef struct XL6XhttpResponseAuthSlice {
    size_t FieldIndex;
    XL6XhttpDigestSlice Slice;
} XL6XhttpResponseAuthSlice;

typedef struct XL6XhttpResponseDigestChallenge {
    uint32 Flags, Algorithm;
    XL6XhttpDigestSlice Realm, Domain, Nonce, Opaque;
    XL6XhttpResponseAuthSlice UnknownAlgorithmName;
} XL6XhttpResponseDigestChallenge;

static inline XL6XhttpResponseAuthSlice xl6XhttpResponseLocateAuthSlice(const xhttpresponse* response,
    xstrview view, size_t first, size_t end)
{
    const uintptr_t token = (uintptr_t)view.Data;
    for (size_t index = first; index < end; ++index) {
        const xhttpfield* header = xrtHttpResponseHeaderAt(response, index);
        const uintptr_t start = (uintptr_t)header->Value.Data;
        if (token >= start && token - start <= header->Value.Size &&
            view.Size <= header->Value.Size - (token - start))
            return (XL6XhttpResponseAuthSlice){index, {token - start, view.Size, true}};
    }
    xrtSetErrorKind(XERR_INTERNAL);
    return (XL6XhttpResponseAuthSlice){0};
}

static inline void xl6XhttpResponseAuthFieldBytes(const xhttpresponse* response,
    const XL6XhttpResponseAuthSlice* slice, xbytesview* output)
{
    *output = (xbytesview){0};
    if (!slice->Slice.Present) return;
    if (slice->FieldIndex >= xrtHttpResponseHeaderCount(response)) {
        xrtSetErrorKind(XERR_RANGE);
        return;
    }
    const xhttpfield* header = xrtHttpResponseHeaderAt(response, slice->FieldIndex);
    xl6XhttpAuthSliceBytes(header->Value.Data, header->Value.Size, &slice->Slice, output);
}

static inline XL6XhttpResponseDigestChallenge xl6XhttpResponseDigestChallengeView(const xhttpresponse* response,
    const xhttpdigestchallenge* value, const void* data, size_t size, size_t start, size_t next)
{
    XL6XhttpResponseDigestChallenge fields = {
        .Flags = value->Flags, .Algorithm = value->Algorithm,
        .Realm = xl6XhttpAuthSlice(value->Realm, data, size),
        .Domain = xl6XhttpAuthSlice(value->Domain, data, size),
        .Nonce = xl6XhttpAuthSlice(value->Nonce, data, size),
        .Opaque = xl6XhttpAuthSlice(value->Opaque, data, size)
    };
    if (value->Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN && value->AlgorithmName.Data) {
        /* In query mode the upstream preserves the input cursor. Only that path needs a field scan. */
        if (data)
            fields.UnknownAlgorithmName = xl6XhttpResponseLocateAuthSlice(response, value->AlgorithmName,
                next, next + 1);
        else
            fields.UnknownAlgorithmName = xl6XhttpResponseLocateAuthSlice(response, value->AlgorithmName,
                start, xrtHttpResponseHeaderCount(response));
    }
    return fields;
}

#define XL6_XHTTP_RESPONSE_DIGEST_NEXT(Name, Native) \
static inline int xl6XhttpResponse##Name(const xhttpresponse* response, const xhttpauthcursor* cursor, \
    void* decoded, size_t capacity, xhttpauthcursor* next, size_t* size, XL6XhttpResponseDigestChallenge* fields) \
{ \
    *next = *cursor; \
    xhttpdigestchallenge raw; \
    xhttpnext status = Native(response, next, decoded, capacity, size, &raw); \
    *fields = status == XHTTP_NEXT_ITEM \
        ? xl6XhttpResponseDigestChallengeView(response, &raw, decoded, *size, cursor->FieldIndex, next->FieldIndex) \
        : (XL6XhttpResponseDigestChallenge){0}; \
    return status; \
}

XL6_XHTTP_RESPONSE_DIGEST_NEXT(DigestChallengeNext, xrtHttpResponseDigestChallengeNext)
XL6_XHTTP_RESPONSE_DIGEST_NEXT(ProxyDigestChallengeNext, xrtHttpResponseProxyDigestChallengeNext)
#undef XL6_XHTTP_RESPONSE_DIGEST_NEXT

#define XL6_XHTTP_RESPONSE_DIGEST_INFO(Name, Native) \
static inline int xl6XhttpResponse##Name(const xhttpresponse* response, uint32 algorithm, \
    void* decoded, size_t capacity, size_t* size, XL6XhttpDigestInfo* info) \
{ \
    xhttpdigestinfo raw; \
    xhttpnext status = Native(response, algorithm, decoded, capacity, size, &raw); \
    *info = status == XHTTP_NEXT_ITEM ? xl6XhttpDigestInfoView(&raw, decoded, *size) : (XL6XhttpDigestInfo){0}; \
    return status; \
}

XL6_XHTTP_RESPONSE_DIGEST_INFO(DigestInfo, xrtHttpResponseDigestInfo)
XL6_XHTTP_RESPONSE_DIGEST_INFO(ProxyDigestInfo, xrtHttpResponseProxyDigestInfo)
#undef XL6_XHTTP_RESPONSE_DIGEST_INFO

#endif
