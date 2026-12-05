#include "transfer_reference.h"

static void complete(XhttpPolicyBenchSample* sample, double start, uint64 checksum,
    const xmemdebugsnapshot* before)
{
    double elapsed = xrtTimer() - start;
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    *sample = (XhttpPolicyBenchSample){elapsed, after.AllocCount - before->AllocCount,
        after.ReallocCount - before->ReallocCount, checksum};
}

int xhttpPolicyBenchRetryStatus(uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        checksum += xrtHttpRetryStatusDefault(503);
        checksum += xrtHttpRetryStatusDefault(404);
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchBackoff(uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        uint64 delay;
        if (!xrtHttpRetryBackoff(100, 1600, 3, &delay)) return 0;
        checksum += delay;
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchRedirectConfig(uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpredirectconfig config;
        xrtHttpRedirectConfigInit(&config);
        checksum += config.Flags + config.MaxHops;
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchRedirect(const xhttprequest* request, xstrview location,
    uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xhttpredirecterror code;
        xhttprequest* next = xrtHttpRedirectRequest(request, 307, location, 0, &code);
        if (!next) return 0;
        checksum += code + xrtHttpRequestHeaderCount(next);
        xrtHttpRequestDestroy(next);
    }
    complete(sample, start, checksum, &before);
    return 1;
}
