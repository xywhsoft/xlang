#ifndef XLANG_XHTTP_VALIDATORS_H
#define XLANG_XHTTP_VALIDATORS_H

#include "xlang_xhttp_headers.h"

typedef struct XL6XhttpRepresentationFacts {
    bool Exists;
    bool HasETag;
    bool HasLastModified;
    bool LastModifiedStrong;
    xtime LastModified;
} XL6XhttpRepresentationFacts;

static inline xhttpetag xl6XhttpETagInput(xbytesview opaque, bool weak)
{
    return (xhttpetag){xl6XhttpBytesAsTextView(opaque), weak};
}

static inline int xl6XhttpETagParse(xbytesview wire, xbytesview* opaque, bool* weak)
{
    xhttpetag tag;
    if (!xrtHttpETagParse(xl6XhttpBytesAsTextView(wire), &tag)) return 0;
    *opaque = xl6XhttpPresentBytes(tag.Opaque);
    *weak = tag.Weak;
    return 1;
}

static inline void xl6XhttpETagTryParse(xbytesview wire, xbytesview* opaque, bool* weak)
{
    xhttpetag tag;
    if (!xrtHttpBridgeETagParseValue(xl6XhttpBytesAsTextView(wire), &tag)) {
        *opaque = (xbytesview){0};
        *weak = false;
        return;
    }
    *opaque = xl6XhttpPresentBytes(tag.Opaque);
    *weak = tag.Weak;
}

static inline int xl6XhttpETagNext(xbytesview list, size_t offset,
    int* status, size_t* next, int* kind, xbytesview* opaque, bool* weak)
{
    xhttpetagitem item = {0};
    *next = offset;
    *status = xrtHttpETagNext(xl6XhttpBytesAsTextView(list), next, &item);
    *kind = item.Kind;
    *opaque = *status == XHTTP_NEXT_ITEM && item.Kind == XHTTP_ETAG_VALUE
        ? xl6XhttpPresentBytes(item.Tag.Opaque) : (xbytesview){0};
    *weak = item.Tag.Weak;
    return *status == XHTTP_NEXT_ERROR ? -1 : 0;
}

static inline bool xl6XhttpETagValid(xbytesview opaque, bool weak)
{
    const xhttpetag tag = xl6XhttpETagInput(opaque, weak);
    return xrtHttpBridgeETagValid(&tag);
}

static inline void xl6XhttpETagStrongEqual(xbytesview left, bool leftWeak, xbytesview right, bool rightWeak, bool* equal)
{
    const xhttpetag ltag = xl6XhttpETagInput(left, leftWeak);
    const xhttpetag rtag = xl6XhttpETagInput(right, rightWeak);
    *equal = xrtHttpETagStrongEqual(&ltag, &rtag);
}

static inline void xl6XhttpETagWeakEqual(xbytesview left, bool leftWeak, xbytesview right, bool rightWeak, bool* equal)
{
    const xhttpetag ltag = xl6XhttpETagInput(left, leftWeak);
    const xhttpetag rtag = xl6XhttpETagInput(right, rightWeak);
    *equal = xrtHttpETagWeakEqual(&ltag, &rtag);
}

static inline void xl6XhttpETagListStrongHas(xbytesview list, xbytesview opaque, bool weak, bool* found)
{
    const xhttpetag tag = xl6XhttpETagInput(opaque, weak);
    *found = xrtHttpETagListStrongHas(xl6XhttpBytesAsTextView(list), &tag);
}

static inline void xl6XhttpETagListWeakHas(xbytesview list, xbytesview opaque, bool weak, bool* found)
{
    const xhttpetag tag = xl6XhttpETagInput(opaque, weak);
    *found = xrtHttpETagListWeakHas(xl6XhttpBytesAsTextView(list), &tag);
}

static inline int xl6XhttpETagWrite(xbytesview opaque, bool weak, void* output, size_t capacity, size_t* size)
{
    const xhttpetag tag = xl6XhttpETagInput(opaque, weak);
    return xrtHttpETagWrite(&tag, output, capacity, size);
}

static inline int xl6XhttpETagBuild(xbytesview opaque, bool weak, char** output, size_t* size)
{
    const xhttpetag tag = xl6XhttpETagInput(opaque, weak);
    *output = xrtHttpETagBuild(&tag, size);
    return *output ? 0 : -1;
}

static inline void xl6XhttpRepresentationDefaults(bool exists, XL6XhttpRepresentationFacts* facts)
{
    *facts = (XL6XhttpRepresentationFacts){.Exists = exists};
}

static inline xhttprepresentation xl6XhttpRepresentationInput(const XL6XhttpRepresentationFacts* facts,
    xbytesview opaque, bool weak)
{
    return (xhttprepresentation){
        .Exists = facts->Exists, .HasETag = facts->HasETag,
        .HasLastModified = facts->HasLastModified, .LastModifiedStrong = facts->LastModifiedStrong,
        .ETag = xl6XhttpETagInput(opaque, weak), .LastModified = facts->LastModified
    };
}

static inline void xl6XhttpPreconditionsEvaluate(xbytesview method, const xhttpheaders* headers,
    const XL6XhttpRepresentationFacts* facts, xbytesview opaque, bool weak, int* decision)
{
    const xhttprepresentation current = xl6XhttpRepresentationInput(facts, opaque, weak);
    *decision = xrtHttpPreconditionsEvaluate(xl6XhttpBytesAsTextView(method),
        xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &current);
}

static inline bool xl6XhttpPreconditionsValidate(xbytesview method, const xhttpheaders* headers,
    const XL6XhttpRepresentationFacts* facts, xbytesview opaque, bool weak)
{
    const xhttprepresentation current = xl6XhttpRepresentationInput(facts, opaque, weak);
    xhttprepresentation checked;
    return xrtHttpBridgePreconditionInputRead(xl6XhttpBytesAsTextView(method),
        xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), &current, &checked);
}

static inline void xl6XhttpIfRangeMatch(xbytesview value, const XL6XhttpRepresentationFacts* facts,
    xbytesview opaque, bool weak, bool* matched)
{
    const xhttprepresentation current = xl6XhttpRepresentationInput(facts, opaque, weak);
    *matched = xrtHttpIfRangeMatch(xl6XhttpBytesAsTextView(value), &current);
}

#endif
