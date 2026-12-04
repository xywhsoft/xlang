#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "reference.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xmqttBenchTicks(void)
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

uint64 xmqttBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xmqttBenchReference(int workload, int count, xbytesview input)
{
    int64 passed = 0;
    switch (workload) {
    case 0:
        for (int i = 0; i < count; ++i) {
            uint32 value;
            size_t consumed;
            xmqttwirestatus status = xmqttVbiRead(input, XMQTT_VERSION_5, &value, &consumed);
            passed += status == XMQTT_WIRE_DONE && value == 321 && consumed == 2;
        }
        break;
    case 1:
        for (int i = 0; i < count; ++i) {
            xmqttfixedheader header;
            xmqttwirestatus status = xmqttHeaderRead(input, NULL, &header);
            passed += status == XMQTT_WIRE_DONE && header.PacketBytes == 131 && header.HeaderBytes == 3;
        }
        break;
    case 2:
        for (int i = 0; i < count; ++i) {
            xmqttframe frame;
            xmqttwirestatus status = xmqttFrameRead(input, NULL, &frame);
            passed += status == XMQTT_WIRE_DONE && frame.Header.PacketBytes == 6 &&
                      frame.Body.Data - input.Data == 2 && frame.Body.Size == 4;
        }
        break;
    case 3:
        for (int i = 0; i < count; ++i) {
            xbytesview field;
            size_t consumed;
            xmqttwirestatus status = xmqttBinaryRead(input, &field, &consumed);
            passed += status == XMQTT_WIRE_DONE && field.Data - input.Data == 2 && field.Size == 2 && consumed == 4;
        }
        break;
    default:
        abort();
    }
    return passed;
}

int64 xmqttBenchWrite(int count, xbytesview input, void* output, size_t capacity)
{
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t written;
        passed += xmqttBinaryWrite(output, capacity, input, &written) && written == 4;
    }
    return passed;
}

static xmemdebugsnapshot before;

void xmqttBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xmqttBenchPrintCounts(int workload, int mode, int count)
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
