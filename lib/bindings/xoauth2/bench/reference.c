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

uint64 xoauth2BenchTicks(void)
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

uint64 xoauth2BenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

int64 xoauth2BenchReference(int workload, int count, xoauth2client* reusable)
{
    int64 sum = 0;
    const char* id = "demo";
    const char* redirect = "http://127.0.0.1/callback";
    switch (workload) {
    case 0:
        for (int i = 0; i < count; ++i) {
            xoauth2config config;
            xoauth2ConfigInit(&config);
            sum += config.UsePkce;
        }
        break;
    case 1:
        for (int i = 0; i < count; ++i) {
            xoauth2client client = {0};
            xoauth2config config = {0};
            config.AuthorizeUrl = "https://id.example.test/auth";
            config.TokenUrl = "https://id.example.test/token";
            config.ClientId = id;
            config.RedirectUri = redirect;
            config.UsePkce = true;
            config.AuthStyle = XOAUTH2_AUTH_AUTO;
            xoauth2UseCustom(&client, &config);
            xoauth2ClientUnit(&client);
            sum++;
        }
        break;
    case 2:
        for (int i = 0; i < count; ++i) {
            xoauth2UseGithub(reusable, id, NULL, redirect);
            sum++;
        }
        break;
    case 3:
        for (int i = 0; i < count; ++i) {
            xoauth2client client = {0};
            xoauth2UseMicrosoft(&client, id, NULL, redirect, NULL);
            if (!client.Config.AuthorizeUrl) abort();
            xoauth2ClientUnit(&client);
            sum++;
        }
        break;
    default:
        abort();
    }
    return sum;
}

static xmemdebugsnapshot before;

void xoauth2BenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xoauth2BenchPrintCounts(int workload, int mode, int count)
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
