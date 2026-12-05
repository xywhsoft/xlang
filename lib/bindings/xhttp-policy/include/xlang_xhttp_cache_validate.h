#ifndef XLANG_XHTTP_CACHE_VALIDATE_H
#define XLANG_XHTTP_CACHE_VALIDATE_H

#include "xlang_xhttp_headers.h"
#include "xlang_xhttp_policy.h"

typedef struct XL6XhttpCacheEntryFacts {
    xtime ResponseTime;
    uint32 Flags;
} XL6XhttpCacheEntryFacts;

typedef struct XL6XhttpCacheCandidate {
    xhttpheaders* Headers;
    xtime ResponseTime;
    uint32 Flags;
} XL6XhttpCacheCandidate;

void xl6XhttpCacheValidatePlan(const XL6XhttpCacheCandidate*, size_t, bool, xhttpcachevalidateplan*);
int xl6XhttpCacheValidateETagsWrite(const XL6XhttpCacheCandidate*, size_t, bool, void*, size_t, size_t*);
void xl6XhttpCache304Select(const xhttpheaders*, const XL6XhttpCacheCandidate*, size_t, void*, size_t, int*, size_t*);
int xl6XhttpCacheSelectedIndex(const void*, size_t, size_t, size_t*);

static inline size_t xl6XhttpCacheIndexWidth(void) { return sizeof(size_t); }

static inline xhttpcacheentry xl6XhttpCacheEntryInput(const xhttpheaders* headers, const XL6XhttpCacheEntryFacts* facts)
{
    return (xhttpcacheentry){xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        facts->ResponseTime, facts->Flags};
}

static inline void xl6XhttpCacheEntryFacts(xtime responseTime, uint32 flags, XL6XhttpCacheEntryFacts* output)
{
    *output = (XL6XhttpCacheEntryFacts){responseTime, flags};
}

static inline bool xl6XhttpCacheEntryValid(const xhttpheaders* headers, const XL6XhttpCacheEntryFacts* facts)
{
    const xhttpcacheentry entry = xl6XhttpCacheEntryInput(headers, facts);
    return xrtHttpCacheEntryValid(&entry);
}

static inline void xl6XhttpCacheIfRange(const xhttpheaders* headers, const XL6XhttpCacheEntryFacts* facts,
    int* kind, xtime* date, xbytesview* opaque, bool* weak)
{
    const xhttpcacheentry entry = xl6XhttpCacheEntryInput(headers, facts);
    xhttpcacheifrange plan = {0};
    *kind = xrtHttpCacheIfRangePlan(&entry, &plan);
    *date = plan.Date;
    *opaque = *kind == XHTTP_CACHE_IF_RANGE_ETAG ? xl6XhttpPresentBytes(plan.ETag.Opaque) : (xbytesview){0};
    *weak = plan.ETag.Weak;
}

static inline void xl6XhttpCachePreconditions(xbytesview method, const xhttpheaders* request,
    const xhttpheaders* headers, const XL6XhttpCacheEntryFacts* facts, int* decision)
{
    const xhttpcacheentry entry = xl6XhttpCacheEntryInput(headers, facts);
    *decision = xrtHttpCachePreconditionsEvaluate(xl6XhttpBytesAsTextView(method),
        xrtHttpHeadersData(request), xrtHttpHeadersCount(request), &entry);
}

static inline void xl6XhttpCacheValidateResult(uint16 status, bool treat5xxAsFailure, int* result)
{
    *result = xrtHttpCacheValidateResult(status, treat5xxAsFailure);
}

static inline void xl6XhttpCacheHeadPlan(uint16 status, const xhttpheaders* headers,
    const XL6XhttpCacheEntryFacts* facts, const xhttpheaders* head, int* decision)
{
    const xhttpcacheentry entry = xl6XhttpCacheEntryInput(headers, facts);
    *decision = xrtHttpCacheHeadPlan(status, &entry, xrtHttpHeadersData(head), xrtHttpHeadersCount(head));
}

static inline void xl6XhttpCacheFieldUpdate(const xhttpheaders* headers, size_t index, bool shared,
    uint32 flags, int* decision)
{
    *decision = xrtHttpCacheFieldUpdate(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        index, shared, flags);
}

static inline void xl6XhttpCacheFieldStore(const xhttpheaders* headers, size_t index, bool shared,
    uint32 actions, int* decision)
{
    *decision = xrtHttpCacheFieldStore(xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers),
        index, shared, actions);
}

static inline void xl6XhttpCacheInvalidationNext(xbytesview method, uint16 status, xbytesview target,
    const xhttpheaders* headers, const xhttpcacheinvalidatecursor* cursor, int* step,
    xhttpcacheinvalidatecursor* next, size_t* field, int* kind, xbytesview* reference)
{
    xhttpcacheinvalidateitem item = {0};
    *next = *cursor;
    *step = xrtHttpCacheInvalidationNext(xl6XhttpBytesAsTextView(method), status, xl6XhttpBytesAsTextView(target),
        xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), next, &item);
    *field = item.Field;
    *kind = item.Kind;
    *reference = *step == XHTTP_NEXT_ITEM ? xl6XhttpPresentBytes(item.Reference) : (xbytesview){0};
}

static inline int xl6XhttpCacheInvalidationWrite(xbytesview target, xbytesview reference, size_t field,
    int kind, void* output, size_t capacity, size_t* size)
{
    const xhttpcacheinvalidateitem item = {xl6XhttpBytesAsTextView(reference), field, kind};
    return xrtHttpCacheInvalidationWrite(xl6XhttpBytesAsTextView(target), &item, output, capacity, size);
}

#endif
