#ifndef XHTTP_POLICY_TRANSFER_REFERENCE_H
#define XHTTP_POLICY_TRANSFER_REFERENCE_H

#include "xlang_xhttp_policy.h"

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

#endif
