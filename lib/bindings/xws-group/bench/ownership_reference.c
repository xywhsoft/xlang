#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "ownership_reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xwsOwnershipBenchTicks(void)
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

uint64 xwsOwnershipBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

static void releaseSource(void* context, cbytes data, size_t size)
{
    (void)data;
    (void)size;
    xrtValueRelease(context);
}

int64 xwsOwnershipBenchReference(int workload, int count, xwsconn* connection,
    xwsgroup* group, xvalue* payload)
{
    int64 sum = 0;
    for (int i = 0; i < count; ++i) {
        switch (workload) {
        case 0:
            if (xrtWsConnState(connection) == XWS_CONN_CLOSED) ++sum;
            break;
        case 1: {
            xwsconn* copy = xrtWsConnRef(connection);
            if (copy) ++sum;
            xrtWsConnDestroy(copy);
            break;
        }
        case 2: {
            xwsdeflate params = {0};
            if (!xrtWsConnDeflate(connection, &params)) ++sum;
            break;
        }
        case 3:
            if (!xrtWsGroupCount(group)) ++sum;
            break;
        case 4: {
            xwsgroup* copy = xrtWsGroupRef(group);
            if (copy) ++sum;
            xrtWsGroupDestroy(copy);
            break;
        }
        case 5: {
            xwsgroupsnapshot* copy = xrtWsGroupSnapshotCreate(group);
            if (copy && !xrtWsGroupSnapshotCount(copy)) ++sum;
            xrtWsGroupSnapshotDestroy(copy);
            break;
        }
        case 6:
        case 7: {
            xbytesview bytes;
            if (!xrtValueGetBytes(payload, &bytes) || !bytes.Size) abort();
            xwsgroupop* op;
            if (workload == 6) {
                xnetref ref = {bytes.Data, bytes.Size, releaseSource, xrtValueRetain(payload)};
                if (!ref.Context) abort();
                op = xrtWsGroupBinaryRefAsync(group, &ref);
                if (!op) ref.Release(ref.Context, ref.Data, ref.Size);
            } else {
                op = xrtWsGroupBinaryAsync(group, bytes);
            }
            if (op && xrtWsGroupOpWaitFor(op, 0) == XWAIT_OK && !xrtWsGroupOpCount(op)) ++sum;
            xrtWsGroupOpDestroy(op);
            break;
        }
        default:
            abort();
        }
    }
    return sum;
}

static xmemdebugsnapshot before;

void xwsOwnershipBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xwsOwnershipBenchPrintCounts(int workload, int mode, int count)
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
