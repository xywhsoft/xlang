#ifndef XLANG_XHTTP_AUTH_H
#define XLANG_XHTTP_AUTH_H

#include "xlang_xhttp_headers.h"

static inline bool xl6XhttpAuthToken68Valid(xbytesview wire)
{
    return xrtHttpAuthToken68Valid(xl6XhttpBytesAsTextView(wire));
}

static inline xbytesview xl6XhttpAuthOptionalBytes(xstrview view)
{
    return view.Data ? xl6XhttpPresentBytes(view) : (xbytesview){0};
}

typedef struct XL6XhttpAuthSlice {
    size_t Offset;
    size_t Length;
    bool Present;
} XL6XhttpAuthSlice;

/* A descriptor is relative to the caller's original buffer or wire input. */
static inline XL6XhttpAuthSlice xl6XhttpAuthSlice(xstrview view, const void* base, size_t size)
{
    if (!view.Data) return (XL6XhttpAuthSlice){0};
    uintptr_t start = (uintptr_t)base;
    uintptr_t field = (uintptr_t)view.Data;
    if (!base || field < start || field - start > size || view.Size > size - (field - start)) {
        xrtSetErrorKind(XERR_INTERNAL);
        return (XL6XhttpAuthSlice){0};
    }
    return (XL6XhttpAuthSlice){field - start, view.Size, true};
}

static inline bool xl6XhttpAuthSliceView(const void* source, size_t size,
    const XL6XhttpAuthSlice* slice, xstrview* value)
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

static inline void xl6XhttpAuthSliceBytes(const void* source, size_t size,
    const XL6XhttpAuthSlice* slice, xbytesview* value)
{
    xstrview view;
    xl6XhttpAuthSliceView(source, size, slice, &view);
    *value = xl6XhttpAuthOptionalBytes(view);
}

static inline void xl6XhttpAuthWireSliceBytes(xbytesview wire, const XL6XhttpAuthSlice* slice, xbytesview* value)
{
    xl6XhttpAuthSliceBytes(wire.Data, wire.Size, slice, value);
}

static inline void xl6XhttpAuthParamNext(xbytesview parameters, size_t offset, int* status, size_t* next,
    uint32* flags, xbytesview* name, xbytesview* value)
{
    xhttpparam parameter = {0};
    *next = offset;
    *status = xrtHttpAuthParamNext(xl6XhttpBytesAsTextView(parameters), next, &parameter);
    *flags = parameter.Flags;
    *name = xl6XhttpAuthOptionalBytes(parameter.Name);
    *value = xl6XhttpAuthOptionalBytes(parameter.Value);
}

static inline void xl6XhttpAuthViews(const xhttpauth* auth, uint32* kind, xbytesview* scheme, xbytesview* data)
{
    *kind = auth->Kind;
    *scheme = xl6XhttpAuthOptionalBytes(auth->Scheme);
    *data = xl6XhttpAuthOptionalBytes(auth->Data);
}

static inline void xl6XhttpChallengeNext(xbytesview challenges, size_t offset, int* status, size_t* next,
    uint32* kind, xbytesview* scheme, xbytesview* data)
{
    xhttpauth auth = {0};
    *next = offset;
    *status = xrtHttpChallengeNext(xl6XhttpBytesAsTextView(challenges), next, &auth);
    xl6XhttpAuthViews(&auth, kind, scheme, data);
}

static inline void xl6XhttpFieldChallengeNext(const xhttpheaders* headers, xbytesview name,
    const xhttpauthcursor* cursor, int* status, xhttpauthcursor* next, uint32* kind,
    xbytesview* scheme, xbytesview* data)
{
    xhttpauth auth = {0};
    *next = *cursor;
    *status = xrtHttpFieldChallengeNext(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        xl6XhttpBytesAsTextView(name), next, &auth);
    xl6XhttpAuthViews(&auth, kind, scheme, data);
}

static inline int xl6XhttpAuthParse(xbytesview wire, uint32* kind, xbytesview* scheme, xbytesview* data)
{
    xhttpauth auth;
    if (!xrtHttpAuthParse(xl6XhttpBytesAsTextView(wire), &auth)) return 0;
    xl6XhttpAuthViews(&auth, kind, scheme, data);
    return 1;
}

static inline int xl6XhttpAuthWrite(xbytesview scheme, xbytesview data, void* output, size_t capacity, size_t* size)
{
    return xrtHttpAuthWrite(xl6XhttpBytesAsTextView(scheme), xl6XhttpBytesAsTextView(data), output, capacity, size);
}

static inline int xl6XhttpAuthBuild(xbytesview scheme, xbytesview data, char** output, size_t* size)
{
    *output = xrtHttpAuthBuild(xl6XhttpBytesAsTextView(scheme), xl6XhttpBytesAsTextView(data), size);
    return *output ? 0 : -1;
}

static inline uint32 xl6XhttpDigestAlgorithmParse(xbytesview name)
{
    return xrtHttpDigestAlgorithmParse(xl6XhttpBytesAsTextView(name));
}

static inline void xl6XhttpDigestAlgorithmName(uint32 algorithm, xbytesview* output)
{
    *output = xl6XhttpAuthOptionalBytes(xrtHttpDigestAlgorithmName(algorithm));
}

static inline uint32 xl6XhttpDigestQopParse(xbytesview name)
{
    return xrtHttpDigestQopParse(xl6XhttpBytesAsTextView(name));
}

static inline void xl6XhttpDigestQopName(uint32 qop, xbytesview* output)
{
    *output = xl6XhttpAuthOptionalBytes(xrtHttpDigestQopName(qop));
}

static inline bool xl6XhttpDigestHexViewValid(xbytesview wire)
{
    return xrtHttpBridgeDigestHexViewValid(xl6XhttpBytesAsTextView(wire));
}

static inline bool xl6XhttpDigestNonceCountWrite(uint32 count, void* output, size_t capacity)
{
    if (capacity < 8) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    xrtHttpBridgeDigestNonceCountWrite(count, output);
    return true;
}

static inline int xl6XhttpExtValueParse(xbytesview wire, xbytesview* charset, xbytesview* language, xbytesview* encoded)
{
    xhttpextvalue value;
    if (!xrtHttpExtValueParse(xl6XhttpBytesAsTextView(wire), &value)) return 0;
    *charset = xl6XhttpPresentBytes(value.Charset);
    *language = xl6XhttpPresentBytes(value.Language);
    *encoded = xl6XhttpPresentBytes(value.Encoded);
    return 1;
}

static inline int xl6XhttpExtValueRead(xbytesview charset, xbytesview language, xbytesview encoded,
    void* output, size_t capacity, size_t* size)
{
    const xhttpextvalue value = {xl6XhttpBytesAsTextView(charset), xl6XhttpBytesAsTextView(language),
        xl6XhttpBytesAsTextView(encoded)};
    return xrtHttpExtValueRead(&value, output, capacity, size);
}

static inline int xl6XhttpExtValueWrite(xbytesview charset, xbytesview language, xbytesview value,
    void* output, size_t capacity, size_t* size)
{
    return xrtHttpExtValueWrite(xl6XhttpBytesAsTextView(charset), xl6XhttpBytesAsTextView(language), value,
        output, capacity, size);
}

static inline int xl6XhttpExtValueBuild(xbytesview charset, xbytesview language, xbytesview value, char** output, size_t* size)
{
    *output = xrtHttpExtValueBuild(xl6XhttpBytesAsTextView(charset), xl6XhttpBytesAsTextView(language), value, size);
    return *output ? 0 : -1;
}

#endif
