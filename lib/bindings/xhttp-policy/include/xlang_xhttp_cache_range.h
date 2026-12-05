#ifndef XLANG_XHTTP_CACHE_RANGE_H
#define XLANG_XHTTP_CACHE_RANGE_H

#include "xlang_xhttp_cache_validate.h"

typedef struct XL6XhttpCacheFragmentInput {
    xtime ResponseTime;
    uint64 BodySize;
    uint16 Status;
    uint32 Flags;
} XL6XhttpCacheFragmentInput;

typedef struct XL6XhttpCacheFragment {
    XL6XhttpCacheEntryFacts Entry;
    xhttpbyterange Range;
    uint64 Length;
    uint16 SourceStatus;
    uint32 Flags;
} XL6XhttpCacheFragment;

typedef struct XL6XhttpCacheFragmentPlan {
    XL6XhttpCacheFragment Fragment;
    int Decision;
    uint32 Actions;
    uint32 Reasons;
} XL6XhttpCacheFragmentPlan;

typedef struct XL6XhttpCacheFragmentCandidate {
    xhttpheaders* Headers;
    XL6XhttpCacheFragment Fragment;
} XL6XhttpCacheFragmentCandidate;

void xl6XhttpCacheCombinePlan(const XL6XhttpCacheFragmentCandidate* stored, size_t count,
    const xhttpheaders* incomingHeaders, const XL6XhttpCacheFragment* incoming, xhttpcachecombineplan* output);

static inline xhttpcachefragment xl6XhttpCacheFragmentRead(const xhttpheaders* headers,
                                                          const XL6XhttpCacheFragment* fragment)
{
    return (xhttpcachefragment){xl6XhttpCacheEntryInput(headers, &fragment->Entry), fragment->Range,
        fragment->Length, fragment->SourceStatus, fragment->Flags};
}

static inline void xl6XhttpCacheFragmentInputInit(XL6XhttpCacheFragmentInput* input)
{
    xhttpcachefragmentinput native;
    xrtHttpCacheFragmentInputInit(&native);
    *input = (XL6XhttpCacheFragmentInput){native.ResponseTime, native.BodySize, native.Status, native.Flags};
}

static inline void xl6XhttpCacheFragmentPlan(xbytesview method, const xhttpheaders* headers,
    const XL6XhttpCacheFragmentInput* input, const xhttpheaders* partHeaders, XL6XhttpCacheFragmentPlan* output)
{
    const xhttpcachefragmentinput native = {xl6XhttpBytesAsTextView(method), xrtHttpHeadersData(headers),
        xrtHttpHeadersCount(headers), partHeaders ? xrtHttpHeadersData(partHeaders) : NULL,
        partHeaders ? xrtHttpHeadersCount(partHeaders) : 0, input->ResponseTime, input->BodySize,
        input->Status, input->Flags};
    xhttpcachefragmentplan plan;
    if (xrtHttpCacheFragmentPlan(&native, &plan) == XHTTP_CACHE_FRAGMENT_ERROR) return;
    const xhttpcachefragment* fragment = &plan.Fragment;
    *output = (XL6XhttpCacheFragmentPlan){
        {{fragment->Entry.ResponseTime, fragment->Entry.Flags}, fragment->Range, fragment->Length,
            fragment->SourceStatus, fragment->Flags},
        plan.Decision, plan.Actions, plan.Reasons};
}

static inline bool xl6XhttpCacheFragmentValid(const xhttpheaders* headers, const XL6XhttpCacheFragment* fragment)
{
    const xhttpcachefragment native = xl6XhttpCacheFragmentRead(headers, fragment);
    return xrtHttpCacheFragmentValid(&native);
}

static inline bool xl6XhttpCacheFragmentComplete(const xhttpheaders* headers, const XL6XhttpCacheFragment* fragment)
{
    const xhttpcachefragment native = xl6XhttpCacheFragmentRead(headers, fragment);
    return xrtHttpCacheFragmentComplete(&native);
}

static inline size_t xl6XhttpCacheIncomingHeaderIndex(void) { return XRT_NPOS; }

static inline bool xl6XhttpCacheCoverageValid(const xhttpbyterange* ranges, size_t count, uint64 length, bool hasLength)
{
    const xhttpcachecoverage coverage = {ranges, count, length, hasLength};
    return xrtHttpCacheCoverageValid(&coverage);
}

static inline void xl6XhttpCacheCoverageCovers(const xhttpbyterange* ranges, size_t count, uint64 length, bool hasLength,
    const xhttpbyterange* target, int* result)
{
    const xhttpcachecoverage coverage = {ranges, count, length, hasLength};
    *result = xrtHttpCacheCoverageCovers(&coverage, target);
}

static inline void xl6XhttpCacheMissingNext(const xhttpbyterange* ranges, size_t count, uint64 length, bool hasLength,
    const xhttpbyterange* target, const xhttpcachemissingcursor* cursor, int* status, xhttpcachemissingcursor* next,
    xhttpbyterange* missing)
{
    const xhttpcachecoverage coverage = {ranges, count, length, hasLength};
    *next = *cursor;
    *missing = (xhttpbyterange){0};
    *status = xrtHttpCacheMissingNext(&coverage, target, next, missing);
}

#endif
