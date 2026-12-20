#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "borrow_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xhttpClientBorrowBenchTicks(void)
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

uint64 xhttpClientBorrowBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xhttpClientBorrowBenchReference(int workload, int count, xhttpclient* http,
    xhttpresult* result)
{
    int64 sum = 0;
    xnetenginestats stats;
    xhttp1callconfig config;
    for (int i = 0; i < count; ++i) {
        switch (workload) {
        case 0:
        case 5:
            if (xrtNetEngineWorkerCount(xrtHttpClientEngine(http)) == 1) ++sum;
            break;
        case 1:
        case 6:
            if (xrtNetEngineStats(xrtHttpClientEngine(http), &stats) && stats.Workers == 1) ++sum;
            break;
        case 2:
        case 7:
            if (xrtHttpResponseStatus(xrtHttpResultResponse(result)) == 200) ++sum;
            break;
        case 3:
        case 8:
            if (xrtHttpResponseHeaderCount(xrtHttpResultResponse(result)) >= 1) ++sum;
            break;
        case 4:
            xrtHttp1CallConfigInit(&config);
            if (config.WriteSize == 16384) ++sum;
            break;
        default:
            abort();
        }
    }
    return sum;
}

static xmemdebugsnapshot before;

void xhttpClientBorrowBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xhttpClientBorrowBenchPrintCounts(int workload, int mode, int count)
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
