#include "reference.h"
#include <string.h>

void xworkSampleHeap(XworkSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XworkSample){0, stats.AllocCount, stats.ReallocCount};
}

/* Keep the native record on the stack where C callers need no heap owner. */
static bool taskCycle(int scenario)
{
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_runtime* runtime = xworkRuntimeCreate(NULL, &issue);
    if (!runtime) return false;
    xwork_task_snapshot* tasks = NULL;
    xwork_event_snapshot* events = NULL;
    bool ok = false;
    if (scenario == 2) {
        ok = xworkRuntimeTaskCount(runtime) == 0;
        goto done;
    }

    xwork_scheduled_task_config config;
    xworkScheduledTaskConfigInit(&config);
    config.sLabel = "book";
    uint64_t id;
    if (!xworkRuntimeCreateScheduledTask(runtime, &config, &id, &issue) ||
        !xworkRuntimeStartScheduledTask(runtime, id, &issue)) goto done;
    if (scenario == 7) {
        xwork_task_info info;
        xworkTaskInfoInit(&info);
        tasks = xworkRuntimeTaskSnapshot(runtime, 0, &issue);
        if (!tasks || !xworkTaskSnapshotFind(tasks, id, &info)) goto done;
        xworkRuntimeRelease(runtime);
        runtime = xworkRuntimeCreate(NULL, &issue);
        uint64_t restored;
        if (!runtime || !xworkRuntimeRestoreTask(runtime, &info, &restored, &issue) || restored != id) goto done;
    } else {
        if (!xworkRuntimeFinishScheduledTask(runtime, id, XWORK_RESULT_OK, "ready", &issue)) goto done;
        if (scenario == 4) {
            xwork_task_info info;
            xworkTaskInfoInit(&info);
            tasks = xworkRuntimeTaskSnapshot(runtime, 0, &issue);
            if (!tasks || !xworkTaskSnapshotFind(tasks, id, &info) ||
                info.eState != XWORK_TASK_SUCCEEDED || !info.sLabel || strlen(info.sLabel) != 4) goto done;
            xwork_event row;
            events = xworkRuntimeEventSnapshot(runtime, 0, 3, &issue);
            if (!events || xworkEventSnapshotCount(events) != 3 ||
                !xworkEventSnapshotAt(events, 2, &row) || row.uTaskId != id || row.uTaskRevision != 3) goto done;
        } else if (scenario == 5) {
            xwork_task_output output;
            xworkTaskOutputInit(&output);
            bool read = xworkRuntimeReadTaskOutput(runtime, id, 0, 0, 1, 3, &output, &issue) &&
                        output.bComplete && output.iResultSize == 3 && output.uResultNext == 4;
            xworkTaskOutputUnit(&output);
            if (!read) goto done;
        } else if (scenario == 6) {
            uint64_t ids[] = {id}, completed;
            if (xworkRuntimeWaitTasks(runtime, ids, 1, XWORK_TASK_WAIT_ANY, 1, NULL, &completed,
                                      &issue) != XWORK_RESULT_OK || completed != id) goto done;
        }
    }
    ok = xworkRuntimeReleaseTask(runtime, id, &issue);
done:
    if (events) xworkEventSnapshotRelease(events);
    if (tasks) xworkTaskSnapshotRelease(tasks);
    if (runtime) xworkRuntimeRelease(runtime);
    return ok;
}

int xworkReference(size_t count, int scenario, XworkSample* sample)
{
    XworkSample before;
    xworkSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xrtUtf8Count(xrtStrView(xworkErrorCodeName(XWORK_ERROR_TIMEOUT))) == 7;
        else if (scenario == 1) {
            xwork_runtime_config config;
            xworkRuntimeConfigInit(&config);
            ok = config.uMaxTasks == 64 && config.iMaxRetainedEventBytes == 8388608;
        } else ok = taskCycle(scenario);
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xworkSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
