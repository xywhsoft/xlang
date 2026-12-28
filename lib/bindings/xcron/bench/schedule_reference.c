#include "schedule_reference.h"
#include <stdlib.h>

/* Each process runs one serial scenario. Exclude this one-time setup from
   both measurement windows when the caller reuses the scheduler. */
static xcronscheduler* shared;

void xcronBenchScheduleStart(void)
{
    if (shared || !xcronSchedulerCreate(1, XCRON_UNIX5, &shared)) abort();
}

void xcronBenchScheduleEnd(void)
{
    if (!xcronSchedulerDestroy(shared)) abort();
    shared = NULL;
}

static void unexpected(void* context)
{
    (void)context;
    abort();
}

int64 xcronBenchSchedule(int mode, int count, xstrview rule)
{
    int64 sum = 0;
    for (int i = 0; i < count; ++i) {
        xcronscheduler* scheduler = shared;
        xcronpoll report;
        if (mode == 0 && !xcronSchedulerCreate(1, XCRON_UNIX5, &scheduler)) abort();
        if (mode != 3) {
            xcronjobid id;
            if (!xcronSchedulerAdd(scheduler, rule, unexpected, NULL, &id)) abort();
            if (!xcronSchedulerRemove(scheduler, id)) abort();
        }
        int state = xcronSchedulerPoll(scheduler, &report);
        sum += state == XCRON_SCHEDULE_IDLE && report.Count == 0 && !report.HasNext;
        if (mode == 0 && !xcronSchedulerDestroy(scheduler)) abort();
    }
    return sum;
}
