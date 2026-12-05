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

int xhttpPolicyBenchCookieOpen(uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xcookiejar* jar = xrtCookieJarCreate(NULL);
        if (!jar) return 0;
        checksum += xrtCookieJarCount(jar) + 1;
        xrtCookieJarRelease(jar);
    }
    complete(sample, start, checksum, &before);
    return 1;
}

static xcookierequestcontext cookieRequest(xstrview url, xtime now)
{
    const uint32 flags = XCOOKIE_REQUEST_HTTP_API | XCOOKIE_REQUEST_HAS_NOW | XCOOKIE_REQUEST_SAME_SITE |
        XCOOKIE_REQUEST_SAFE_METHOD;
    return (xcookierequestcontext){flags, url, {0}, now};
}

int xhttpPolicyBenchCookieWrite(xcookiejar* jar, xstrview url, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample)
{
    const xcookierequestcontext context = cookieRequest(url, now);
    char wire[64];
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t size;
        if (!xrtCookieJarWrite(jar, &context, wire, sizeof(wire), &size)) return 0;
        checksum += size;
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchCookieBuild(xcookiejar* jar, xstrview url, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample)
{
    const xcookierequestcontext context = cookieRequest(url, now);
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        size_t size;
        char* field = xrtCookieJarBuild(jar, &context, &size);
        if (!field) return 0;
        checksum += size;
        xrtFree(field);
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchCookieSnapshot(xcookiejar* jar, xtime now, uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xcookiesnapshot* snapshot = xrtCookieJarSnapshot(jar, now);
        if (!snapshot) return 0;
        checksum += xrtCookieSnapshotCount(snapshot);
        xrtCookieSnapshotDestroy(snapshot);
    }
    complete(sample, start, checksum, &before);
    return 1;
}

int xhttpPolicyBenchSetCookieParse(xbytesview input, uint64 iterations, XhttpPolicyBenchSample* sample)
{
    xmemdebugsnapshot before;
    xrtMemDebugSnapshot(&before);
    const double start = xrtTimer();
    const xstrview field = {(const char*)input.Data, input.Size};
    uint64 checksum = 0;
    for (uint64 index = 0; index < iterations; ++index) {
        xsetcookie parsed;
        if (!xrtSetCookieParse(field, &parsed)) return 0;
        checksum += parsed.Flags + (uint64)parsed.MaxAge;
    }
    complete(sample, start, checksum, &before);
    return 1;
}
