#ifndef XLANG_XHTTP_DIGEST_H
#define XLANG_XHTTP_DIGEST_H

#include "xlang_xhttp_auth.h"

typedef XL6XhttpAuthSlice XL6XhttpDigestSlice;

typedef struct XL6XhttpDigestChallenge {
    uint32 Flags;
    uint32 Algorithm;
    XL6XhttpDigestSlice Realm, Domain, Nonce, Opaque;
    XL6XhttpDigestSlice UnknownAlgorithmName;
} XL6XhttpDigestChallenge;

typedef struct XL6XhttpDigestCredentials {
    uint32 Flags;
    uint32 Algorithm;
    uint32 Qop;
    uint32 NonceCount;
    XL6XhttpDigestSlice Username, UsernameLanguage, Realm, Nonce, Uri, Cnonce, Response, Opaque;
    XL6XhttpDigestSlice UnknownAlgorithmName;
} XL6XhttpDigestCredentials;

typedef struct XL6XhttpDigestInfo {
    uint32 Flags;
    uint32 Algorithm;
    uint32 Qop;
    uint32 NonceCount;
    XL6XhttpDigestSlice NextNonce, Response, Cnonce;
} XL6XhttpDigestInfo;

#define xl6XhttpDigestSliceBytes xl6XhttpAuthSliceBytes
#define xl6XhttpDigestWireSliceBytes xl6XhttpAuthWireSliceBytes

static inline XL6XhttpDigestInfo xl6XhttpDigestInfoView(const xhttpdigestinfo* value,
    const void* data, size_t size)
{
    return (XL6XhttpDigestInfo){
        .Flags = value->Flags, .Algorithm = value->Algorithm,
        .Qop = value->Qop, .NonceCount = value->NonceCount,
        .NextNonce = xl6XhttpAuthSlice(value->NextNonce, data, size),
        .Response = xl6XhttpAuthSlice(value->Response, data, size),
        .Cnonce = xl6XhttpAuthSlice(value->Cnonce, data, size)
    };
}

static inline int xl6XhttpDigestChallengeRead(xbytesview wire, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestChallenge* output)
{
    xhttpdigestchallenge value;
    if (!xrtHttpDigestChallengeRead(xl6XhttpBytesAsTextView(wire), data, capacity, size, &value)) return 0;
    *output = (XL6XhttpDigestChallenge){
        .Flags = value.Flags, .Algorithm = value.Algorithm,
        .Realm = xl6XhttpAuthSlice(value.Realm, data, *size),
        .Domain = xl6XhttpAuthSlice(value.Domain, data, *size),
        .Nonce = xl6XhttpAuthSlice(value.Nonce, data, *size),
        .Opaque = xl6XhttpAuthSlice(value.Opaque, data, *size),
        .UnknownAlgorithmName = value.Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN
            ? xl6XhttpAuthSlice(value.AlgorithmName, wire.Data, wire.Size) : (XL6XhttpDigestSlice){0}
    };
    return 1;
}

static inline XL6XhttpDigestCredentials xl6XhttpDigestCredentialsView(const xhttpdigestauth* value,
    const void* data, size_t size, xstrview wire)
{
    return (XL6XhttpDigestCredentials){
        .Flags = value->Flags, .Algorithm = value->Algorithm, .Qop = value->Qop, .NonceCount = value->NonceCount,
        .Username = xl6XhttpAuthSlice(value->Username, data, size),
        .UsernameLanguage = xl6XhttpAuthSlice(value->UsernameLanguage, data, size),
        .Realm = xl6XhttpAuthSlice(value->Realm, data, size),
        .Nonce = xl6XhttpAuthSlice(value->Nonce, data, size),
        .Uri = xl6XhttpAuthSlice(value->Uri, data, size),
        .Cnonce = xl6XhttpAuthSlice(value->Cnonce, data, size),
        .Response = xl6XhttpAuthSlice(value->Response, data, size),
        .Opaque = xl6XhttpAuthSlice(value->Opaque, data, size),
        .UnknownAlgorithmName = value->Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN
            ? xl6XhttpAuthSlice(value->AlgorithmName, wire.Data, wire.Size) : (XL6XhttpDigestSlice){0}
    };
}

static inline int xl6XhttpDigestAuthRead(xbytesview wire, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestCredentials* output)
{
    xhttpdigestauth value;
    const xstrview text = xl6XhttpBytesAsTextView(wire);
    if (!xrtHttpDigestAuthRead(text, data, capacity, size, &value)) return 0;
    *output = xl6XhttpDigestCredentialsView(&value, data, *size, text);
    return 1;
}

static inline int xl6XhttpDigestInfoRead(xbytesview wire, uint32 algorithm, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestInfo* output)
{
    xhttpdigestinfo value;
    if (!xrtHttpDigestInfoRead(xl6XhttpBytesAsTextView(wire), algorithm, data, capacity, size, &value)) return 0;
    *output = xl6XhttpDigestInfoView(&value, data, *size);
    return 1;
}

static inline int xl6XhttpDigestChallengeWrite(uint32 flags, uint32 algorithm, xbytesview realm, xbytesview nonce,
    xbytesview domain, xbytesview opaque, xbytesview algorithmName, void* output, size_t capacity, size_t* size)
{
    const xhttpdigestchallenge value = {
        .Flags = flags, .Algorithm = algorithm, .Realm = xl6XhttpBytesAsTextView(realm),
        .Nonce = xl6XhttpBytesAsTextView(nonce), .Domain = xl6XhttpBytesAsTextView(domain),
        .Opaque = xl6XhttpBytesAsTextView(opaque), .AlgorithmName = xl6XhttpBytesAsTextView(algorithmName)
    };
    return xrtHttpDigestChallengeWrite(&value, output, capacity, size);
}

static inline xhttpdigestauth xl6XhttpDigestAuthInput(uint32 flags, uint32 algorithm, uint32 qop, uint32 nonceCount,
    xbytesview username, xbytesview realm, xbytesview nonce, xbytesview uri, xbytesview cnonce, xbytesview response,
    xbytesview usernameLanguage, xbytesview opaque, xbytesview algorithmName)
{
    return (xhttpdigestauth){
        .Flags = flags, .Algorithm = algorithm, .Qop = qop, .NonceCount = nonceCount,
        .Username = xl6XhttpBytesAsTextView(username), .UsernameLanguage = xl6XhttpBytesAsTextView(usernameLanguage),
        .Realm = xl6XhttpBytesAsTextView(realm), .Nonce = xl6XhttpBytesAsTextView(nonce), .Uri = xl6XhttpBytesAsTextView(uri),
        .Cnonce = xl6XhttpBytesAsTextView(cnonce), .Response = xl6XhttpBytesAsTextView(response),
        .Opaque = xl6XhttpBytesAsTextView(opaque), .AlgorithmName = xl6XhttpBytesAsTextView(algorithmName)
    };
}

static inline int xl6XhttpDigestAuthWrite(uint32 flags, uint32 algorithm, uint32 qop, uint32 nonceCount,
    xbytesview username, xbytesview realm, xbytesview nonce, xbytesview uri, xbytesview cnonce, xbytesview response,
    xbytesview usernameLanguage, xbytesview opaque, xbytesview algorithmName, void* output, size_t capacity, size_t* size)
{
    const xhttpdigestauth value = xl6XhttpDigestAuthInput(flags, algorithm, qop, nonceCount,
        username, realm, nonce, uri, cnonce, response, usernameLanguage, opaque, algorithmName);
    return xrtHttpDigestAuthWrite(&value, output, capacity, size);
}

static inline int xl6XhttpDigestInfoWrite(uint32 flags, uint32 algorithm, uint32 qop, uint32 nonceCount,
    xbytesview nextNonce, xbytesview response, xbytesview cnonce, void* output, size_t capacity, size_t* size)
{
    const xhttpdigestinfo value = {
        .Flags = flags, .Algorithm = algorithm, .Qop = qop, .NonceCount = nonceCount,
        .NextNonce = xl6XhttpBytesAsTextView(nextNonce), .Response = xl6XhttpBytesAsTextView(response),
        .Cnonce = xl6XhttpBytesAsTextView(cnonce)
    };
    return xrtHttpDigestInfoWrite(&value, output, capacity, size);
}

static inline int xl6XhttpDigestChallengeWriteFrom(const XL6XhttpDigestChallenge* fields, const void* data,
    size_t dataSize, xbytesview wire, void* output, size_t capacity, size_t* size)
{
    xhttpdigestchallenge value = {.Flags = fields->Flags, .Algorithm = fields->Algorithm};
    if (!xl6XhttpAuthSliceView(data, dataSize, &fields->Realm, &value.Realm) ||
        !xl6XhttpAuthSliceView(data, dataSize, &fields->Domain, &value.Domain) ||
        !xl6XhttpAuthSliceView(data, dataSize, &fields->Nonce, &value.Nonce) ||
        !xl6XhttpAuthSliceView(data, dataSize, &fields->Opaque, &value.Opaque) ||
        !xl6XhttpAuthSliceView(wire.Data, wire.Size, &fields->UnknownAlgorithmName, &value.AlgorithmName)) return 0;
    return xrtHttpDigestChallengeWrite(&value, output, capacity, size);
}

static inline bool xl6XhttpDigestAuthBorrow(const XL6XhttpDigestCredentials* fields, const void* data,
    size_t dataSize, xbytesview wire, xhttpdigestauth* value)
{
    *value = (xhttpdigestauth){
        .Flags = fields->Flags, .Algorithm = fields->Algorithm, .Qop = fields->Qop, .NonceCount = fields->NonceCount
    };
    return xl6XhttpAuthSliceView(data, dataSize, &fields->Username, &value->Username) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->UsernameLanguage, &value->UsernameLanguage) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Realm, &value->Realm) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Nonce, &value->Nonce) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Uri, &value->Uri) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Cnonce, &value->Cnonce) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Response, &value->Response) &&
        xl6XhttpAuthSliceView(data, dataSize, &fields->Opaque, &value->Opaque) &&
        xl6XhttpAuthSliceView(wire.Data, wire.Size, &fields->UnknownAlgorithmName, &value->AlgorithmName);
}

static inline int xl6XhttpDigestAuthWriteFrom(const XL6XhttpDigestCredentials* fields, const void* data,
    size_t dataSize, xbytesview wire, void* output, size_t capacity, size_t* size)
{
    xhttpdigestauth value;
    return xl6XhttpDigestAuthBorrow(fields, data, dataSize, wire, &value) &&
        xrtHttpDigestAuthWrite(&value, output, capacity, size);
}

static inline int xl6XhttpDigestInfoWriteFrom(const XL6XhttpDigestInfo* fields, const void* data, size_t dataSize,
    void* output, size_t capacity, size_t* size)
{
    xhttpdigestinfo value = {
        .Flags = fields->Flags, .Algorithm = fields->Algorithm, .Qop = fields->Qop, .NonceCount = fields->NonceCount
    };
    if (!xl6XhttpAuthSliceView(data, dataSize, &fields->NextNonce, &value.NextNonce) ||
        !xl6XhttpAuthSliceView(data, dataSize, &fields->Response, &value.Response) ||
        !xl6XhttpAuthSliceView(data, dataSize, &fields->Cnonce, &value.Cnonce)) return 0;
    return xrtHttpDigestInfoWrite(&value, output, capacity, size);
}

#endif
