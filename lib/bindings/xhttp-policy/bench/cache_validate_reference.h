#ifndef XHTTP_POLICY_CACHE_VALIDATE_REFERENCE_H
#define XHTTP_POLICY_CACHE_VALIDATE_REFERENCE_H

#include "transfer_reference.h"
#include "xlang_xhttp_cache_validate.h"

int xhttpPolicyBenchValidationPlan(const xhttpheaders* first, const xhttpheaders* second, uint64 iterations,
    XhttpPolicyBenchSample* result);
int xhttpPolicyBenchValidation304(const xhttpheaders* response, const xhttpheaders* first, const xhttpheaders* second,
    void* output, size_t capacity, uint64 iterations, XhttpPolicyBenchSample* result);
int xhttpPolicyBenchCachedCondition(const xhttpheaders* request, const xhttpheaders* stored, uint64 iterations,
    XhttpPolicyBenchSample* result);
int xhttpPolicyBenchInvalidationCursor(const xhttpheaders* response, xbytesview target, uint64 iterations,
    XhttpPolicyBenchSample* result);
int xhttpPolicyBenchInvalidationWrite(xbytesview target, xbytesview reference, void* output, size_t capacity,
    uint64 iterations, XhttpPolicyBenchSample* result);

#endif
