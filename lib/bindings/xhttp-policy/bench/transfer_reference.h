#ifndef XHTTP_POLICY_TRANSFER_REFERENCE_H
#define XHTTP_POLICY_TRANSFER_REFERENCE_H

#include "xlang_xhttp_policy.h"
#include "xlang_xhttp_cache_policy.h"

typedef struct XhttpPolicyBenchSample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XhttpPolicyBenchSample;

int xhttpPolicyBenchRetryStatus(uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchBackoff(uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchRedirectConfig(uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchRedirect(const xhttprequest*, xstrview location, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCookieOpen(uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCookieWrite(xcookiejar*, xstrview url, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCookieBuild(xcookiejar*, xstrview url, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCookieSnapshot(xcookiejar*, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchSetCookieParse(xbytesview input, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCacheFields(const xhttpheaders* headers, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCacheClocks(const xhttpcachecontrol* control, const xhttpcachetime* metadata,
    uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCacheStoreInput(xbytesview method, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCacheStorePlan(const xhttpcachecontrol* request, const xhttpcachecontrol* response,
    const xhttpcachetime* metadata, xbytesview method, uint64 iterations, XhttpPolicyBenchSample* sample);
int xhttpPolicyBenchCacheUsePlan(const xhttpcachecontrol* request, const xhttpcachecontrol* response,
    const xhttpcacheage* age, const xhttpcachefreshness* freshness, const xhttpcacheuseinput* input,
    uint64 iterations, XhttpPolicyBenchSample* sample);

#endif
