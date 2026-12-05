#include "cache_range_reference.h"

static int record(const xmemdebugsnapshot* before, double start, uint64 checksum, XhttpPolicyBenchSample* result)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *result = (XhttpPolicyBenchSample){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
    return 1;
}

int xhttpPolicyBenchFragmentPlan(const xhttpheaders* headers, uint64 iterations, XhttpPolicyBenchSample* result)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcachefragmentinput input;
        xrtHttpCacheFragmentInputInit(&input);
        input.Method = XRT_STR_LITERAL("GET");
        input.Fields = xrtHttpHeadersData(headers);
        input.FieldCount = xrtHttpHeadersCount(headers);
        input.Status = 200;
        input.BodySize = 5;
        input.Flags = XHTTP_CACHE_FRAGMENT_HEADERS_COMPLETE;
        xhttpcachefragmentplan plan;
        if (xrtHttpCacheFragmentPlan(&input, &plan) != XHTTP_CACHE_FRAGMENT_STORE) return 0;
        checksum += plan.Actions + plan.Fragment.Range.Last + plan.Fragment.Length;
    }
    return record(&before, start, checksum, result);
}

static xhttpcachefragment referenceFragment(const xhttpheaders* headers, const XL6XhttpCacheFragment* facts)
{
    return (xhttpcachefragment){
        {xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), facts->Entry.ResponseTime, facts->Entry.Flags},
        facts->Range, facts->Length, facts->SourceStatus, facts->Flags};
}

int xhttpPolicyBenchFragmentComplete(const xhttpheaders* headers, const XL6XhttpCacheFragment* fragment,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachefragment stored = referenceFragment(headers, fragment);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        if (xrtHttpCacheFragmentComplete(&stored)) ++checksum;
    }
    return record(&before, start, checksum, result);
}

int xhttpPolicyBenchMissing(const xhttpbyterange* ranges, size_t count, const xhttpbyterange* target,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachecoverage coverage = {ranges, count, 10, true};
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcachemissingcursor cursor;
        xrtHttpCacheMissingCursorInit(&cursor);
        xhttpbyterange missing;
        if (xrtHttpCacheMissingNext(&coverage, target, &cursor, &missing) != XHTTP_NEXT_ITEM) return 0;
        checksum += missing.First + missing.Last + cursor.Next;
    }
    return record(&before, start, checksum, result);
}

int xhttpPolicyBenchFragmentCombine(const xhttpheaders* headers, const XL6XhttpCacheFragment* left,
    const XL6XhttpCacheFragment* right, const xhttpheaders* incoming, const XL6XhttpCacheFragment* middle,
    uint64 iterations, XhttpPolicyBenchSample* result)
{
    const xhttpcachefragment stored[] = {referenceFragment(headers, left), referenceFragment(headers, right)};
    const xhttpcachefragment next = referenceFragment(incoming, middle);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 i = 0; i < iterations; ++i) {
        xhttpcachecombineplan plan;
        if (xrtHttpCacheCombinePlan(stored, 2, &next, &plan) != XHTTP_CACHE_COMBINE_APPLY) return 0;
        checksum += plan.Actions + plan.Range.Last + plan.ResultCount + plan.Length;
    }
    return record(&before, start, checksum, result);
}
