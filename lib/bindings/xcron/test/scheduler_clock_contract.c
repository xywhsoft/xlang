#define XRT_MODULE_CORE
#define XRT_MODULE_TIME
#define XRT_MODULE_ATOMIC
#define XRT_MODULE_WAIT
#define XRT_MODULE_EVENT_WAITER
#define XRT_IMPLEMENTATION
#include <xrt.h>
#include <assert.h>
#include <stdio.h>

static xtime wall;

static xtime readWall(void)
{
    return wall;
}

static xtime readPreciseWall(uint32* fraction)
{
    *fraction = 0;
    return wall;
}

#define xrtNow readWall
#define __xrtNowWithSubMs readPreciseWall
#include "xcron.c"
#include "scheduler.c"
#undef __xrtNowWithSubMs
#undef xrtNow

typedef struct CallbackState {
    unsigned references;
    unsigned called;
} CallbackState;

static bool retain(const void* raw)
{
    CallbackState* state = (CallbackState*)raw;
    assert(state->references != 0);
    ++state->references;
    return true;
}

static bool release(const void* raw)
{
    CallbackState* state = (CallbackState*)raw;
    assert(state->references != 0);
    --state->references;
    return true;
}

static void callback(void* raw)
{
    CallbackState* state = raw;
    assert(state->references == 3);
    ++state->called;
}

static bool visitReference(xrtownershipref reference, void* raw)
{
    CallbackState* expected = raw;
    assert(reference.Data == expected);
    return true;
}

int main(void)
{
    static const xrtownershipops ops = {0};
    CallbackState state = {.references = 1};
    XL6XcronCallbackOwner owner = {{.Data = &state, .Ops = &ops}, retain, release};
    XL6XcronScheduler* scheduler;
    xcronjobid job;
    xcronpoll report;
    const xtime last = INT64_MAX - INT64_MAX % 1000;
    const char expression[] = "* * * * * *";
    const char invalid[] = "60 * * * * *";
    wall = last - 2000;

    assert(xl6XcronSchedulerCreate(1, XCRON_SECONDS6, &scheduler) == 0);
    assert(!xl6XcronSchedulerAdd(scheduler, (xstrview){invalid, sizeof(invalid) - 1}, callback, &state, &owner, &job));
    assert(state.references == 1);
    xrtErrorFree(xrtTakeError());
    assert(xl6XcronSchedulerPoll(scheduler, &report) == XCRON_SCHEDULE_IDLE && !report.HasNext);

    assert(xl6XcronSchedulerAdd(scheduler, (xstrview){expression, sizeof(expression) - 1}, callback, &state, &owner, &job));
    assert(state.references == 2);
    assert(xl6XcronSchedulerPolicy.TraceRaw(scheduler, visitReference, &state));
    wall += 1000;
    assert(xl6XcronSchedulerPoll(scheduler, &report) == XCRON_SCHEDULE_DISPATCHED);
    assert(report.Count == 1 && report.HasNext && report.Next == last);
    assert(state.references == 2 && state.called == 1);

    wall = last;
    assert(xl6XcronSchedulerPoll(scheduler, &report) == XCRON_SCHEDULE_DISPATCHED);
    assert(report.Count == 1 && !report.HasNext);
    assert(state.references == 1 && state.called == 2);
    assert(xl6XcronSchedulerPolicy.TraceRaw(scheduler, visitReference, NULL));
    assert(!xl6XcronSchedulerRemove(scheduler, job));
    xrtErrorFree(xrtTakeError());

    wall = last - 1000;
    xcronjobid nextJob;
    assert(xl6XcronSchedulerAdd(scheduler, (xstrview){expression, sizeof(expression) - 1}, callback, &state, &owner, &nextJob));
    assert(nextJob != job && state.references == 2);
    assert(xl6XcronSchedulerPolicy.Destroy(scheduler));
    assert(state.references == 1 && state.called == 2);
    puts("xcron scheduler terminal callback checks passed");
    return 0;
}
