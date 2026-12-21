#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "guard_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xhttpPolicyGuardBenchTicks(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceCounter(&value)) abort();
    return (uint64)value.QuadPart;
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value)) abort();
    return (uint64)value.tv_sec * UINT64_C(1000000000) + (uint64)value.tv_nsec;
#endif
}

uint64 xhttpPolicyGuardBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xhttpPolicyGuardBenchReference(int workload, int count, xbytesview input,
    xbytesview token, xbytesview label, void* output, size_t capacity,
    xhttpdigestreplay* replay, xhttpcache* cache)
{
    int64 sum = 0;
    const xstrview name = {(const char*)input.Data, input.Size};
    const xstrview nonce = {(const char*)token.Data, token.Size};
    const xstrview client = {(const char*)label.Data, label.Size};
    xhttpdigestpolicy policy;
    xhttpdigestreplaystats stats;
    xhttpcachestats snapshot;
    size_t used = 0;
    for (int i = 0; i < count; ++i) {
        switch (workload) {
        case 0:
            xrtHttpDigestPolicyInit(&policy);
            if (policy.Algorithms == XHTTP_DIGEST_ALGORITHMS_SHA2) ++sum;
            break;
        case 1:
            if (xrtHttpDigestReplayStats(replay, &stats) && stats.Entries == 0) ++sum;
            break;
        case 2:
            if (capacity >= sizeof(xhttpdigestreplaykey) &&
                xrtHttpDigestReplayKey(name, nonce, client, output)) ++sum;
            break;
        case 3:
            if (xrtHttpDigestHash(XHTTP_DIGEST_ALGORITHM_SHA256, input.Data, input.Size,
                    output, capacity, &used) && used == 64) ++sum;
            break;
        case 4:
        case 5:
            if (xrtHttpCacheStats(cache, &snapshot) && snapshot.Entries == 0) ++sum;
            break;
        default:
            abort();
        }
    }
    return sum;
}

static xmemdebugsnapshot before;

void xhttpPolicyGuardBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xhttpPolicyGuardBenchPrintCounts(int workload, int mode, int count)
{
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    printf("counts %d %d %d %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 "\n",
        workload, mode, count, after.AllocCount - before.AllocCount,
        after.FreeCount - before.FreeCount, after.ReallocCount - before.ReallocCount,
        (int64_t)after.LiveCount - (int64_t)before.LiveCount,
        (int64_t)after.LiveBytes - (int64_t)before.LiveBytes);
    fflush(stdout);
}

/* The C path compares the same canonical domain without constructing a string.
 * Both workloads use an owned, stateless policy and the original XRT jar. */
static bool rejectExample(void* data, xstrview domain)
{
    (void)data;
    return domain.Size == 12 && memcmp(domain.Data, "example.test", 12) == 0;
}

static void releaseExample(void* data)
{
    (void)data;
}

static xcookiejarconfig suffixConfig(void)
{
    xcookiejarconfig config;
    xrtCookieJarConfigInit(&config);
    config.IsPublicSuffix = rejectExample;
    return config;
}

int xhttpPolicyGuardBenchJar(xcookiejar** output)
{
    xcookiejarconfig config = suffixConfig();
    *output = xrtCookieJarCreateOwned(&config, releaseExample);
    return *output ? 0 : -1;
}

int64 xhttpPolicyGuardBenchSuffix(int workload, int count, xcookiejar* jar, xstrview url, xbytesview field)
{
    int64 sum = 0;
    if (workload == 6) {
        xcookiejarconfig config = suffixConfig();
        for (int i = 0; i < count; ++i) {
            xcookiejar* next = xrtCookieJarCreateOwned(&config, releaseExample);
            if (!next) abort();
            if (xrtCookieJarCount(next) == 0) ++sum;
            xrtCookieJarRelease(next);
        }
    } else {
        xstrview cookie = {(const char*)field.Data, field.Size};
        for (int i = 0; i < count; ++i) {
            xcookiereject reason = XCOOKIE_REJECT_NONE;
            if (xrtCookieJarStoreUrl(jar, url, cookie, &reason) == XCOOKIE_STORE_REJECTED &&
                reason == XCOOKIE_REJECT_PUBLIC_SUFFIX) ++sum;
        }
    }
    return sum;
}
