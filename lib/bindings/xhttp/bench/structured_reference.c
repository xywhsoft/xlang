#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "structured_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xhttpStructuredBenchTicks(void)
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

uint64 xhttpStructuredBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xhttpStructuredBenchReference(int workload, int count, xbytesview input, void* output, size_t capacity)
{
    int64 sum = 0;
    xstrview wire = {(const char*)input.Data, input.Size};
    xhttpstructureddictionaryentry pair[2] = {0};
    pair[0].Key = (xstrview){"u", 1};
    pair[0].Member.Kind = XHTTP_STRUCTURED_MEMBER_ITEM;
    pair[0].Member.Item.Bare.Type = XHTTP_STRUCTURED_INTEGER;
    pair[0].Member.Item.Bare.Number = 5;
    pair[1].Key = (xstrview){"i", 1};
    pair[1].Member.Kind = XHTTP_STRUCTURED_MEMBER_ITEM;
    pair[1].Member.Item.Bare.Type = XHTTP_STRUCTURED_BOOLEAN;
    pair[1].Member.Item.Bare.Number = 1;
    const xstrview names[] = {{"one", 3}, {"a,b", 3}};
    for (int i = 0; i < count; ++i) {
        size_t used = 0;
        xhttppriority priority;
        xhttpstructureddictionarymember member;
        switch (workload) {
        case 0:
            if (xrtHttpPriorityValueParse(wire, &priority) && priority.Urgency == 5 && priority.Incremental) ++sum;
            break;
        case 1:
        case 2:
            if (xrtHttpStructuredDictionaryAt(wire, 0, &member) == XHTTP_NEXT_ITEM &&
                member.Member.Bare.Number == 5) ++sum;
            break;
        case 3:
            if (xrtHttpStructuredDictionaryWrite(pair, 2, output, capacity, &used) && used == 6) ++sum;
            break;
        case 4:
            if (xrtHttpProxyAliasesWrite(names, 2, output, capacity, &used) && used == 9) ++sum;
            break;
        default:
            abort();
        }
    }
    return sum;
}

static xmemdebugsnapshot before;

void xhttpStructuredBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xhttpStructuredBenchPrintCounts(int workload, int mode, int count)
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
