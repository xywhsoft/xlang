#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "future_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xwsClientFutureBenchTicks(void)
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

uint64 xwsClientFutureBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xwsClientFutureBenchReference(int workload, int count, xfuture* pending,
    xwsclientresult* reply)
{
    int64 sum = 0;
    xfutureresult resolved;
    xwsclientconfig defaults;
    for (int i = 0; i < count; ++i) {
        switch (workload) {
        case 0:
            if (xrtFutureState(pending) == XFUTURE_RESOLVED) ++sum;
            break;
        case 1:
            if (xrtFutureResult(pending, &resolved) && resolved.State == XFUTURE_RESOLVED) {
                xwsclientresult* value = xrtWsClientResultRef(resolved.Value);
                if (value) ++sum;
                xrtWsClientResultDestroy(value);
            }
            break;
        case 2:
            if (!xrtWsClientResultConnection(reply) &&
                xrtHttpResponseStatus(xrtWsClientResultResponse(reply)) == 101) ++sum;
            break;
        case 3: {
            xwsclientresult* copy = xrtWsClientResultRef(reply);
            if (copy) ++sum;
            xrtWsClientResultDestroy(copy);
            break;
        }
        case 4:
            xrtWsClientConfigInit(&defaults);
            if (!defaults.RequireDeflate) ++sum;
            break;
        case 5:
            if (xrtFutureResult(pending, &resolved) && resolved.State == XFUTURE_RESOLVED &&
                !xrtWsClientResultConnection(resolved.Value) &&
                xrtHttpResponseStatus(xrtWsClientResultResponse(resolved.Value)) == 101) ++sum;
            break;
        default:
            abort();
        }
    }
    return sum;
}

static xmemdebugsnapshot before;

void xwsClientFutureBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xwsClientFutureBenchPrintCounts(int workload, int mode, int count)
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
