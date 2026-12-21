#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "reference.h"
#include "xlang_xcron_local.h"
#include <string.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

uint64 xcronBenchTicks(void)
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

uint64 xcronBenchFrequency(void)
{
#ifdef _WIN32
    LARGE_INTEGER value;
    if (!QueryPerformanceFrequency(&value)) abort();
    return (uint64)value.QuadPart;
#else
    return UINT64_C(1000000000);
#endif
}

static void unusedCallback(void* context)
{
    (void)context;
    abort();
}

int64 xcronBenchReference(int workload, int count, const xcronexpression* expression, xstrview rule)
{
    int64 sum = 0;
    switch (workload) {
    case 0:
        for (int i = 0; i < count; ++i) {
            xcronexpression compiled;
            bool ok = xcronExpressionCompile(rule, XCRON_UNIX5, &compiled, NULL);
            sum += ok && compiled.Fields[0] == 1;
        }
        break;
    case 1:
        for (int i = 0; i < count; ++i) {
            bool matches;
            bool ok = xcronCalendarMatch(expression, 900000, &matches, NULL);
            sum += ok && matches;
        }
        break;
    case 2:
        for (int i = 0; i < count; ++i) {
            xtime next;
            xcroncalendarissue issue;
            int state = xcronCalendarNext(expression, 1, 3600000, 0, &next, &issue);
            sum += state == XCRON_CALENDAR_FOUND && next == 900000 && issue.Code == XCRON_CALENDAR_OK;
        }
        break;
    case 3:
        for (int i = 0; i < count; ++i) {
            xcroncalendarcursor cursor;
            xtime next;
            xcroncalendarissue issue;
            if (!xcronCalendarCursorInit(&cursor, expression, 1, 3600000, 0, NULL)) abort();
            int state = xcronCalendarCursorStep(&cursor, 1, &next, &issue);
            sum += state == XCRON_CALENDAR_FOUND && next == 900000 && issue.Code == XCRON_CALENDAR_OK;
        }
        break;
    case 7: {
        xcroncalendarcursor cursor;
        for (int i = 0; i < count; ++i) {
            xtime next;
            xcroncalendarissue reset, issue;
            if (!xcronCalendarCursorInit(&cursor, expression, 1, 3600000, 0, &reset)) abort();
            int state = xcronCalendarCursorStep(&cursor, 1, &next, &issue);
            sum += reset.Code == XCRON_CALENDAR_OK && state == XCRON_CALENDAR_FOUND &&
                   next == 900000 && issue.Code == XCRON_CALENDAR_OK;
        }
        break;
    }
    case 4:
        for (int i = 0; i < count; ++i) {
            xcronscheduler* scheduler = NULL;
            xcronjobid id;
            xcronpoll report;
            if (!xcronSchedulerCreate(1, XCRON_UNIX5, &scheduler)) abort();
            if (!xcronSchedulerAdd(scheduler, rule, unusedCallback, NULL, &id)) abort();
            if (!xcronSchedulerRemove(scheduler, id)) abort();
            int state = xcronSchedulerPoll(scheduler, &report);
            sum += state == XCRON_SCHEDULE_IDLE && report.Count == 0 && !report.HasNext;
            if (!xcronSchedulerDestroy(scheduler)) abort();
        }
        break;
    case 5:
        for (int i = 0; i < count; ++i)
            sum += xl6XcronLocalNext(rule, 1700000000) > 1700000000;
        break;
    case 6:
        for (int i = 0; i < count; ++i) {
            char* text = xl6XcronLocalDescribe(rule);
            sum += text && strlen(text) == sizeof("minute=*/15; hour=*; day=*; month=*; weekday=*") - 1;
            xrtFree(text);
        }
        break;
    default:
        abort();
    }
    return sum;
}

static xmemdebugsnapshot before;

void xcronBenchStartCounts(void)
{
    xrtMemDebugSnapshot(&before);
    if (!before.Enabled) abort();
}

void xcronBenchPrintCounts(int workload, int mode, int count)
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
