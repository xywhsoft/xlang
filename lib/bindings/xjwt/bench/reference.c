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

static const char secret[] = "local-xjwt-bench-key";

static xjwtconfig benchConfig(void)
{
    xjwtconfig config;
    xjwtConfigInit(&config);
    config.KeyPem = secret;
    config.KeyId = "bench";
    return config;
}

char* xjwtBenchPrepareToken(const xvalue* claims)
{
    const xjwtconfig config = benchConfig();
    return xjwtSign(&config, claims);
}

uint64_t xjwtBenchTicks(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceCounter(&value)) abort();
    return (uint64_t)value.QuadPart;
#else
    struct timespec value;
    if (clock_gettime(CLOCK_MONOTONIC, &value)) abort();
    return (uint64_t)value.tv_sec * UINT64_C(1000000000) + (uint64_t)value.tv_nsec;
#endif
}

uint64_t xjwtBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64_t)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64_t xjwtBenchReference(int workload, int count, const xvalue* claims,
    const char* token, const char* pem)
{
    int64_t sum = 0;
    switch (workload) {
    case 0: {
        const xjwtconfig config = benchConfig();
        for (int i = 0; i < count; ++i) {
            char* result = xjwtSign(&config, claims);
            sum += result != NULL && *result != '\0';
            xrtFree(result);
        }
        break;
    }
    case 1:
        for (int i = 0; i < count; ++i) {
            xvalue* result = xjwtVerify(token, secret, NULL);
            sum += result != NULL;
            xrtValueRelease(result);
        }
        break;
    case 2:
        for (int i = 0; i < count; ++i) {
            int alg;
            const char* kid;
            xvalue* result = xjwtDecodeHeader(token, &alg, &kid);
            sum += (result != NULL) + alg + (kid != NULL);
            xrtFree((void*)kid);
            xrtValueRelease(result);
        }
        break;
    case 3:
        for (int i = 0; i < count; ++i) {
            xjwtkey* key = xjwtKeyParse(pem);
            sum += key != NULL;
            xjwtKeyFree(key);
        }
        break;
    default:
        abort();
    }
    return sum;
}

static xmemdebugsnapshot before;

void xjwtBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xjwtBenchPrintCounts(int workload, int mode, int count)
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

int64_t xjwtBenchReuse(int workload, int count, const char* token,
    const xjwtkey* key, const xjwtjwks* keys)
{
    int64_t sum = 0;
    for (int i = 0; i < count; ++i) {
        xvalue* result = workload == 1 ? xjwtVerifyKey(token, key, NULL)
                                      : xjwtVerifyJwks(token, keys, NULL);
        sum += result != NULL;
        xrtValueRelease(result);
    }
    return sum;
}

/* The calling benchmark is single-threaded. Print only after all snapshots:
 * the last mark is outside the scope of the managed xlang handle. */
static xmemdebugsnapshot marks[4];

void xjwtBenchMark(int stage)
{
    if (stage < 0 || stage >= 4) abort();
    xrtMemDebugSnapshot(&marks[stage]);
    if (!marks[stage].Enabled) abort();
}

void xjwtBenchReportMarks(int kind, int mode)
{
    for (int stage = 1; stage < 4; ++stage) {
        const xmemdebugsnapshot* start = &marks[stage - 1];
        const xmemdebugsnapshot* end = &marks[stage];
        printf("phase %d %d %d %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 "\n",
            kind, mode, stage, end->AllocCount - start->AllocCount,
            end->FreeCount - start->FreeCount, end->ReallocCount - start->ReallocCount,
            (int64_t)end->LiveCount - (int64_t)start->LiveCount,
            (int64_t)end->LiveBytes - (int64_t)start->LiveBytes);
    }
}

void xjwtBenchLifecycle(int kind, const char* text)
{
    xjwtBenchMark(0);
    if (kind == 1) {
        xjwtkey* key = xjwtKeyParse(text);
        if (!key) abort();
        xjwtBenchMark(1);
        xjwtKeyFree(key);
    } else {
        xjwtjwks* keys = xjwtJwksParse(text);
        if (!keys) abort();
        xjwtBenchMark(1);
        xjwtJwksFree(keys);
    }
    xjwtBenchMark(2);
    xjwtBenchMark(3);
    xjwtBenchReportMarks(kind, 0);
}
