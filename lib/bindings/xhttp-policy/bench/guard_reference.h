#ifndef XLANG_XHTTP_POLICY_GUARD_BENCH_REFERENCE_H
#define XLANG_XHTTP_POLICY_GUARD_BENCH_REFERENCE_H

#include <xlang_xhttp_policy.h>

uint64 xhttpPolicyGuardBenchTicks(void);
uint64 xhttpPolicyGuardBenchFrequency(void);
int64 xhttpPolicyGuardBenchReference(int workload, int count, xbytesview input,
    xbytesview token, xbytesview label, void* output, size_t capacity,
    xhttpdigestreplay* replay, xhttpcache* cache);
int xhttpPolicyGuardBenchJar(xcookiejar** output);
int64 xhttpPolicyGuardBenchSuffix(int workload, int count, xcookiejar* jar, xstrview url, xbytesview field);
void xhttpPolicyGuardBenchStartCounts(void);
void xhttpPolicyGuardBenchPrintCounts(int workload, int mode, int count);

#endif
