#ifndef XLANG_XHTTP_POLICY_CACHE_RANGE_REFERENCE_H
#define XLANG_XHTTP_POLICY_CACHE_RANGE_REFERENCE_H

#include "cache_validate_reference.h"
#include "xlang_xhttp_cache_range.h"

int xhttpPolicyBenchFragmentPlan(const xhttpheaders* headers, uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchFragmentComplete(const xhttpheaders* headers, const XL6XhttpCacheFragment* fragment,
    uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchMissing(const xhttpbyterange* ranges, size_t count, const xhttpbyterange* target,
    uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchFragmentCombine(const xhttpheaders* stored, const XL6XhttpCacheFragment* left,
    const XL6XhttpCacheFragment* right, const xhttpheaders* incoming, const XL6XhttpCacheFragment* middle,
    uint64 iterations, XhttpPolicyBenchSample* result);

#endif
