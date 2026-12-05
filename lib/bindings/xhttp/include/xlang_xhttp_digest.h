#ifndef XLANG_XHTTP_DIGEST_H
#define XLANG_XHTTP_DIGEST_H

#include "xlang_xhttp_auth.h"

typedef struct XL6XhttpDigestSlice {
    size_t Offset;
    size_t Length;
    bool Present;
} XL6XhttpDigestSlice;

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

/* The returned descriptors contain offsets only. A caller keeps the original buffer or wire bytes. */
static inline XL6XhttpDigestSlice xl6XhttpDigestSlice(xstrview view, const void* base, size_t size)
{
    if (!view.Data) return (XL6XhttpDigestSlice){0};
    uintptr_t start = (uintptr_t)base;
    uintptr_t field = (uintptr_t)view.Data;
    if (!base || field < start || field - start > size || view.Size > size - (field - start)) {
        xrtSetErrorKind(XERR_INTERNAL);
        return (XL6XhttpDigestSlice){0};
    }
    return (XL6XhttpDigestSlice){field - start, view.Size, true};
}

static inline bool xl6XhttpDigestSliceView(const void* source, size_t size,
    const XL6XhttpDigestSlice* slice, xstrview* value)
{
    *value = (xstrview){0};
    if (!slice->Present) return true;
    if ((size && !source) || slice->Offset > size || slice->Length > size - slice->Offset) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    const char* base = source ? source : "";
    *value = (xstrview){base + slice->Offset, slice->Length};
    return true;
}

static inline void xl6XhttpDigestSliceBytes(const void* source, size_t size,
    const XL6XhttpDigestSlice* slice, xbytesview* value)
{
    xstrview view;
    xl6XhttpDigestSliceView(source, size, slice, &view);
    *value = xl6XhttpAuthOptionalBytes(view);
}

static inline void xl6XhttpDigestWireSliceBytes(xbytesview wire, const XL6XhttpDigestSlice* slice, xbytesview* value)
{
    xl6XhttpDigestSliceBytes(wire.Data, wire.Size, slice, value);
}

static inline int xl6XhttpDigestChallengeRead(xbytesview wire, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestChallenge* output)
{
    xhttpdigestchallenge value;
    if (!xrtHttpDigestChallengeRead(xl6XhttpBytesAsTextView(wire), data, capacity, size, &value)) return 0;
    *output = (XL6XhttpDigestChallenge){
        .Flags = value.Flags, .Algorithm = value.Algorithm,
        .Realm = xl6XhttpDigestSlice(value.Realm, data, *size),
        .Domain = xl6XhttpDigestSlice(value.Domain, data, *size),
        .Nonce = xl6XhttpDigestSlice(value.Nonce, data, *size),
        .Opaque = xl6XhttpDigestSlice(value.Opaque, data, *size),
        .UnknownAlgorithmName = value.Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN
            ? xl6XhttpDigestSlice(value.AlgorithmName, wire.Data, wire.Size) : (XL6XhttpDigestSlice){0}
    };
    return 1;
}

static inline int xl6XhttpDigestAuthRead(xbytesview wire, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestCredentials* output)
{
    xhttpdigestauth value;
    if (!xrtHttpDigestAuthRead(xl6XhttpBytesAsTextView(wire), data, capacity, size, &value)) return 0;
    *output = (XL6XhttpDigestCredentials){
        .Flags = value.Flags, .Algorithm = value.Algorithm, .Qop = value.Qop, .NonceCount = value.NonceCount,
        .Username = xl6XhttpDigestSlice(value.Username, data, *size),
        .UsernameLanguage = xl6XhttpDigestSlice(value.UsernameLanguage, data, *size),
        .Realm = xl6XhttpDigestSlice(value.Realm, data, *size),
        .Nonce = xl6XhttpDigestSlice(value.Nonce, data, *size),
        .Uri = xl6XhttpDigestSlice(value.Uri, data, *size),
        .Cnonce = xl6XhttpDigestSlice(value.Cnonce, data, *size),
        .Response = xl6XhttpDigestSlice(value.Response, data, *size),
        .Opaque = xl6XhttpDigestSlice(value.Opaque, data, *size),
        .UnknownAlgorithmName = value.Algorithm == XHTTP_DIGEST_ALGORITHM_UNKNOWN
            ? xl6XhttpDigestSlice(value.AlgorithmName, wire.Data, wire.Size) : (XL6XhttpDigestSlice){0}
    };
    return 1;
}

static inline int xl6XhttpDigestInfoRead(xbytesview wire, uint32 algorithm, void* data, size_t capacity,
    size_t* size, XL6XhttpDigestInfo* output)
{
    xhttpdigestinfo value;
    if (!xrtHttpDigestInfoRead(xl6XhttpBytesAsTextView(wire), algorithm, data, capacity, size, &value)) return 0;
    *output = (XL6XhttpDigestInfo){
        .Flags = value.Flags, .Algorithm = value.Algorithm, .Qop = value.Qop, .NonceCount = value.NonceCount,
        .NextNonce = xl6XhttpDigestSlice(value.NextNonce, data, *size),
        .Response = xl6XhttpDigestSlice(value.Response, data, *size),
        .Cnonce = xl6XhttpDigestSlice(value.Cnonce, data, *size)
    };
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

static inline int xl6XhttpDigestAuthWrite(uint32 flags, uint32 algorithm, uint32 qop, uint32 nonceCount,
    xbytesview username, xbytesview realm, xbytesview nonce, xbytesview uri, xbytesview cnonce, xbytesview response,
    xbytesview usernameLanguage, xbytesview opaque, xbytesview algorithmName, void* output, size_t capacity, size_t* size)
{
    const xhttpdigestauth value = {
        .Flags = flags, .Algorithm = algorithm, .Qop = qop, .NonceCount = nonceCount,
        .Username = xl6XhttpBytesAsTextView(username), .UsernameLanguage = xl6XhttpBytesAsTextView(usernameLanguage),
        .Realm = xl6XhttpBytesAsTextView(realm), .Nonce = xl6XhttpBytesAsTextView(nonce), .Uri = xl6XhttpBytesAsTextView(uri),
        .Cnonce = xl6XhttpBytesAsTextView(cnonce), .Response = xl6XhttpBytesAsTextView(response),
        .Opaque = xl6XhttpBytesAsTextView(opaque), .AlgorithmName = xl6XhttpBytesAsTextView(algorithmName)
    };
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
    if (!xl6XhttpDigestSliceView(data, dataSize, &fields->Realm, &value.Realm) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Domain, &value.Domain) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Nonce, &value.Nonce) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Opaque, &value.Opaque) ||
        !xl6XhttpDigestSliceView(wire.Data, wire.Size, &fields->UnknownAlgorithmName, &value.AlgorithmName)) return 0;
    return xrtHttpDigestChallengeWrite(&value, output, capacity, size);
}

static inline int xl6XhttpDigestAuthWriteFrom(const XL6XhttpDigestCredentials* fields, const void* data,
    size_t dataSize, xbytesview wire, void* output, size_t capacity, size_t* size)
{
    xhttpdigestauth value = {
        .Flags = fields->Flags, .Algorithm = fields->Algorithm, .Qop = fields->Qop, .NonceCount = fields->NonceCount
    };
    if (!xl6XhttpDigestSliceView(data, dataSize, &fields->Username, &value.Username) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->UsernameLanguage, &value.UsernameLanguage) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Realm, &value.Realm) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Nonce, &value.Nonce) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Uri, &value.Uri) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Cnonce, &value.Cnonce) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Response, &value.Response) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Opaque, &value.Opaque) ||
        !xl6XhttpDigestSliceView(wire.Data, wire.Size, &fields->UnknownAlgorithmName, &value.AlgorithmName)) return 0;
    return xrtHttpDigestAuthWrite(&value, output, capacity, size);
}

static inline int xl6XhttpDigestInfoWriteFrom(const XL6XhttpDigestInfo* fields, const void* data, size_t dataSize,
    void* output, size_t capacity, size_t* size)
{
    xhttpdigestinfo value = {
        .Flags = fields->Flags, .Algorithm = fields->Algorithm, .Qop = fields->Qop, .NonceCount = fields->NonceCount
    };
    if (!xl6XhttpDigestSliceView(data, dataSize, &fields->NextNonce, &value.NextNonce) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Response, &value.Response) ||
        !xl6XhttpDigestSliceView(data, dataSize, &fields->Cnonce, &value.Cnonce)) return 0;
    return xrtHttpDigestInfoWrite(&value, output, capacity, size);
}

#endif
