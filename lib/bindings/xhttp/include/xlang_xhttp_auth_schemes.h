#ifndef XLANG_XHTTP_AUTH_SCHEMES_H
#define XLANG_XHTTP_AUTH_SCHEMES_H

#include "xlang_xhttp_auth.h"

typedef struct XL6XhttpBasicCredentials {
    XL6XhttpAuthSlice User, Password;
} XL6XhttpBasicCredentials;

typedef struct XL6XhttpBasicChallenge {
    XL6XhttpAuthSlice Realm;
    bool Utf8;
} XL6XhttpBasicChallenge;

typedef struct XL6XhttpBearerChallenge {
    uint32 Flags;
    XL6XhttpAuthSlice Realm, Scope, Error, ErrorDescription, ErrorUri;
} XL6XhttpBearerChallenge;

static inline XL6XhttpBasicChallenge xl6XhttpBasicChallengeView(const xhttpbasicchallenge* value,
    const void* data, size_t size)
{
    return (XL6XhttpBasicChallenge){xl6XhttpAuthSlice(value->Realm, data, size), value->Utf8};
}

static inline XL6XhttpBearerChallenge xl6XhttpBearerChallengeView(const xhttpbearerchallenge* value,
    const void* data, size_t size)
{
    return (XL6XhttpBearerChallenge){
        .Flags = value->Flags, .Realm = xl6XhttpAuthSlice(value->Realm, data, size),
        .Scope = xl6XhttpAuthSlice(value->Scope, data, size),
        .Error = xl6XhttpAuthSlice(value->Error, data, size),
        .ErrorDescription = xl6XhttpAuthSlice(value->ErrorDescription, data, size),
        .ErrorUri = xl6XhttpAuthSlice(value->ErrorUri, data, size)
    };
}

static inline XL6XhttpBasicCredentials xl6XhttpBasicCredentialsView(const xhttpbasicauth* value,
    const void* data, size_t size)
{
    return (XL6XhttpBasicCredentials){
        .User = xl6XhttpAuthSlice(value->User, data, size),
        .Password = xl6XhttpAuthSlice(value->Password, data, size)
    };
}

static inline int xl6XhttpBasicRead(xbytesview wire, void* output, size_t capacity,
    size_t* size, XL6XhttpBasicCredentials* result)
{
    xhttpbasicauth value;
    if (!xrtHttpBasicRead(xl6XhttpBytesAsTextView(wire), output, capacity, size, &value)) return 0;
    *result = xl6XhttpBasicCredentialsView(&value, output, *size);
    return 1;
}

static inline int xl6XhttpBasicWrite(xbytesview user, xbytesview password, void* output, size_t capacity, size_t* size)
{
    return xrtHttpBasicWrite(xl6XhttpBytesAsTextView(user), xl6XhttpBytesAsTextView(password), output, capacity, size);
}

static inline int xl6XhttpBasicWriteFrom(const XL6XhttpBasicCredentials* fields, const void* decoded,
    size_t decodedSize, void* output, size_t capacity, size_t* size)
{
    xstrview user, password;
    if (!xl6XhttpAuthSliceView(decoded, decodedSize, &fields->User, &user) ||
        !xl6XhttpAuthSliceView(decoded, decodedSize, &fields->Password, &password)) return 0;
    return xrtHttpBasicWrite(user, password, output, capacity, size);
}

static inline int xl6XhttpBasicChallengeRead(xbytesview wire, void* output, size_t capacity,
    size_t* size, XL6XhttpBasicChallenge* result)
{
    xhttpbasicchallenge value;
    if (!xrtHttpBasicChallengeRead(xl6XhttpBytesAsTextView(wire), output, capacity, size, &value)) return 0;
    *result = xl6XhttpBasicChallengeView(&value, output, *size);
    return 1;
}

static inline int xl6XhttpBasicChallengeWrite(xbytesview realm, bool utf8, void* output, size_t capacity, size_t* size)
{
    return xrtHttpBasicChallengeWrite(xl6XhttpBytesAsTextView(realm), utf8, output, capacity, size);
}

static inline int xl6XhttpBasicChallengeWriteFrom(const XL6XhttpBasicChallenge* fields, const void* decoded,
    size_t decodedSize, void* output, size_t capacity, size_t* size)
{
    xstrview realm;
    if (!xl6XhttpAuthSliceView(decoded, decodedSize, &fields->Realm, &realm)) return 0;
    return xrtHttpBasicChallengeWrite(realm, fields->Utf8, output, capacity, size);
}

static inline bool xl6XhttpBearerTokenValid(xbytesview token)
{
    return xrtHttpBearerTokenValid(xl6XhttpBytesAsTextView(token));
}

static inline int xl6XhttpBearerRead(xbytesview wire, XL6XhttpAuthSlice* result)
{
    xstrview token;
    if (!xrtHttpBearerRead(xl6XhttpBytesAsTextView(wire), &token)) return 0;
    *result = xl6XhttpAuthSlice(token, wire.Data, wire.Size);
    return 1;
}

static inline int xl6XhttpBearerWrite(xbytesview token, void* output, size_t capacity, size_t* size)
{
    return xrtHttpBearerWrite(xl6XhttpBytesAsTextView(token), output, capacity, size);
}

static inline int xl6XhttpBearerWriteFrom(xbytesview wire, const XL6XhttpAuthSlice* tokenSlice,
    void* output, size_t capacity, size_t* size)
{
    xstrview token;
    if (!xl6XhttpAuthSliceView(wire.Data, wire.Size, tokenSlice, &token)) return 0;
    return xrtHttpBearerWrite(token, output, capacity, size);
}

static inline int xl6XhttpBearerChallengeRead(xbytesview wire, void* output, size_t capacity,
    size_t* size, XL6XhttpBearerChallenge* result)
{
    xhttpbearerchallenge value;
    if (!xrtHttpBearerChallengeRead(xl6XhttpBytesAsTextView(wire), output, capacity, size, &value)) return 0;
    *result = xl6XhttpBearerChallengeView(&value, output, *size);
    return 1;
}

static inline int xl6XhttpBearerChallengeWrite(uint32 flags, xbytesview realm, xbytesview scope, xbytesview error,
    xbytesview description, xbytesview errorUri, void* output, size_t capacity, size_t* size)
{
    const xhttpbearerchallenge value = {
        .Flags = flags, .Realm = xl6XhttpBytesAsTextView(realm), .Scope = xl6XhttpBytesAsTextView(scope),
        .Error = xl6XhttpBytesAsTextView(error), .ErrorDescription = xl6XhttpBytesAsTextView(description),
        .ErrorUri = xl6XhttpBytesAsTextView(errorUri)
    };
    return xrtHttpBearerChallengeWrite(&value, output, capacity, size);
}

static inline int xl6XhttpBearerChallengeWriteFrom(const XL6XhttpBearerChallenge* fields, const void* decoded,
    size_t decodedSize, void* output, size_t capacity, size_t* size)
{
    xhttpbearerchallenge value = {.Flags = fields->Flags};
    if (!xl6XhttpAuthSliceView(decoded, decodedSize, &fields->Realm, &value.Realm) ||
        !xl6XhttpAuthSliceView(decoded, decodedSize, &fields->Scope, &value.Scope) ||
        !xl6XhttpAuthSliceView(decoded, decodedSize, &fields->Error, &value.Error) ||
        !xl6XhttpAuthSliceView(decoded, decodedSize, &fields->ErrorDescription, &value.ErrorDescription) ||
        !xl6XhttpAuthSliceView(decoded, decodedSize, &fields->ErrorUri, &value.ErrorUri)) return 0;
    return xrtHttpBearerChallengeWrite(&value, output, capacity, size);
}

#endif
