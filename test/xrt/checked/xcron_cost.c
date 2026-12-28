#include "xcron_cost.h"
#include <stdlib.h>

/* Successful operations only. As in the raw C baseline, abort on unexpected
 * failures. The xlang client additionally supports exception unwinding. */
int64 xcronCostBatch(XL6XcronScheduler* scheduler, XL6XcronEntry* entry, xstrview rule, int count)
{
    int64 sum = 0;
    for (int i = 0; i < count; ++i) {
        xcronjobid id = 0;
        xcronpoll report = {0};
        if (xl6XcronSchedulerAddPrepared(scheduler, rule, entry, &id) != 1 || xrtGetError()) abort();
        if (!xl6XcronSchedulerRemove(scheduler, id)) abort();
        int state = xl6XcronSchedulerPoll(scheduler, &report);
        if (xrtGetError()) abort();
        sum += state == XCRON_SCHEDULE_IDLE && report.Count == 0 && !report.HasNext;
    }
    return sum;
}

/* Start a new error scope and pin the receiver for each operation. The
 * prepared callback needs its own pin only while addPrepared is active. */
static void enter(xl6_foreign_error_scope* scope, XL6_ForeignView* view, XL6_ForeignViewCallV1* call)
{
    if (!xl6ForeignCallBegin(scope) || !xl6ForeignViewCallBeginV1(view, call, NULL, 0)) abort();
}

static void leave(xl6_foreign_error_scope* scope, XL6_ForeignViewCallV1* call)
{
    if (!xl6ForeignViewCallEndV1(call) || !xl6ForeignCallEnd(scope).ok) abort();
}

int64 xcronCostChecked(XL6_ForeignView* scheduler, XL6_ForeignView* action, xstrview rule, int count)
{
    int64 sum = 0;
    for (int i = 0; i < count; ++i) {
        xl6_foreign_error_scope scope;
        XL6_ForeignViewCallV1 add = {0}, callback = {0}, removeJob = {0}, poll = {0};
        xcronjobid id = 0;
        xcronpoll report = {0};
        enter(&scope, scheduler, &add);
        if (!xl6ForeignViewCallBeginV1(action, &callback, NULL, 0)) abort();
        if (xl6XcronSchedulerAddPrepared(add.raw, rule, callback.raw, &id) != 1 ||
                scope.failed || xrtGetError()) abort();
        if (!xl6ForeignViewCallEndV1(&callback)) abort();
        leave(&scope, &add);

        enter(&scope, scheduler, &removeJob);
        if (!xl6XcronSchedulerRemove(removeJob.raw, id)) abort();
        leave(&scope, &removeJob);

        enter(&scope, scheduler, &poll);
        int state = xl6XcronSchedulerPoll(poll.raw, &report);
        if (scope.failed || xrtGetError()) abort();
        leave(&scope, &poll);
        sum += state == XCRON_SCHEDULE_IDLE && report.Count == 0 && !report.HasNext;
    }
    return sum;
}
