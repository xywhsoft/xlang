#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "reference.h"
#include <xrt_decl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

/* Optional Win64 TinyCC experiment. Keep the producer and control at
 * the same cache-line offsets in each DLL and verify the allocator too. */
#ifdef CORE_DLL_OFFSET
#if !defined(__TINYC__) || !defined(_WIN32) || !defined(__x86_64__)
#error Matched DLL offsets require the Windows x64 TinyCC backend
#endif
#define CORE_ALIGN __asm__(".p2align 6,0x90\n\t.space " CORE_DLL_OFFSET ",0x90");
#else
#define CORE_ALIGN
#endif

CORE_ALIGN
int core_perf_bytes(int64_t seed, char** data, size_t* size)
{
    *size=0;
    *data=xrtMalloc(257);
    if (!*data) return 1;
    for (size_t i=0;i<257;++i) ((unsigned char*)*data)[i]=(unsigned char)(i+seed);
    *size=257;
    return 0;
}

CORE_ALIGN
int core_perf_text(int64_t seed, char** data, size_t* size)
{
    size_t length=16+(seed&31);
    *size=0;
    *data=xrtMalloc(length+1);
    if (!*data) return 1;
    memset(*data,'x',length);
    (*data)[length]='\0';
    *size=length;
    return 0;
}

CORE_ALIGN
int64_t core_perf_reference(int64_t workload, int64_t count, int64_t seed)
{
    int64_t sum=0;
    switch (workload) {
    case 0:
        for (int64_t i=0;i<count;i+=3) sum+=(i^seed)&1023;
        break;
    case 1: {
        char* data;
        size_t size;
        if (core_perf_bytes(seed,&data,&size)) abort();
        for (int64_t pass=0;pass<count;++pass)
            for (size_t i=0;i<size;++i) sum+=(unsigned char)data[i];
        xrtFree(data);
        break;
    }
    case 2:
        for (int64_t i=0;i<count;++i) {
            char* data;
            size_t size;
            if (core_perf_text(seed+i,&data,&size)) abort();
            sum+=(int64_t)size;
            xrtFree(data);
        }
        break;
    case 3: {
        const int64_t data[]={seed,2,3,5,7,11,13,17,19,23,29,31,37,41,43,47};
        for (int64_t pass=0;pass<count;++pass)
            for (size_t i=0;i<sizeof(data)/sizeof(data[0]);++i) sum+=data[i];
        break;
    }
    default: abort();
    }
    return sum;
}

uint64_t core_perf_ticks(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceCounter(&value)) abort();
    return (uint64_t)value.QuadPart;
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC,&value)) abort();
    return (uint64_t)value.tv_sec*UINT64_C(1000000000)+(uint64_t)value.tv_nsec;
#endif
}

uint64_t core_perf_frequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64_t)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

static xmemdebugsnapshot before;

void core_perf_begin_counts(void)
{
    xrtMemDebugSnapshot(&before);
}

void core_perf_end_counts(int64_t workload, int64_t mode)
{
    xmemdebugsnapshot after;
    xrtMemDebugSnapshot(&after);
    if (!before.Enabled || !after.Enabled) return;
#ifdef CORE_DLL_OFFSET
    if (!workload && !mode)
        printf("positions %d %d %d %d\n", (int)((uintptr_t)core_perf_text & 63),
            (int)((uintptr_t)core_perf_reference & 63), (int)((uintptr_t)xrtMalloc & 63),
            (int)((uintptr_t)xrtFree & 63));
#endif
    printf("counts %" PRId64 " %" PRId64 " %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 "\n",
        workload,mode,after.AllocCount-before.AllocCount,after.FreeCount-before.FreeCount,
        after.ReallocCount-before.ReallocCount,(int64_t)after.LiveCount-(int64_t)before.LiveCount,
        (int64_t)after.LiveBytes-(int64_t)before.LiveBytes);
    fflush(stdout);
}
