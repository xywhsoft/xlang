#include "xlang_xwork.h"
#include <string.h>

/* Offline C oracle. Never start a process, model request, scheduler or tool. */
int xl6WorkRuntimeProbe(void)
{
    xwork_runtime_config limits;
    xwork_error error;
    memset(&error, 0x7f, sizeof(error));
    xworkErrorInit(&error);
    if (error.eCode || error.uHttpStatus || error.sMessage[0] || error.tModelError.eCode ||
        error.tModelError.iHttpStatus) return 1;
    xworkRuntimeConfigInit(&limits);
    if (limits.uSize != sizeof(limits) || limits.uAbiVersion != XWORK_ABI_VERSION) return 2;
    for (int i = 0; i < 4; ++i) {
        xwork_runtime_config bad = limits;
        if (i == 0) --bad.uSize;
        if (i == 1) --bad.uAbiVersion;
        if (i == 2) bad.uMaxTasks = 65537;
        if (i == 3) bad.iMaxRetainedEventBytes = 1;
        xwork_runtime* unexpected = xworkRuntimeCreate(&bad, &error);
        if (unexpected) {
            xworkRuntimeRelease(unexpected);
            return 3;
        }
        if (error.eCode != XWORK_ERROR_INVALID_ARGUMENT || !error.sMessage[0]) return 4;
    }
    xwork_runtime* runtime = xworkRuntimeCreate(&limits, &error);
    if (!runtime) return 5;
    xwork_runtime* held = xworkRuntimeRef(runtime);
    xworkRuntimeRelease(runtime);
    if (!held) return 6;
    int result = error.eCode || error.sMessage[0] || xworkRuntimeTaskCount(held) ||
                 xworkRuntimeArtifactCount(held) || xworkRuntimeScheduleCount(held) ||
                 xworkRuntimeMcpServerCount(held) ? 7 : 0;
    xwork_task_snapshot* tasks = xworkRuntimeTaskSnapshot(held, 0, &error);
    xwork_event_snapshot* events = xworkRuntimeEventSnapshot(held, 0, 0, &error);
    xworkRuntimeRelease(held);
    if (!tasks || !events) result = 8;
    if (tasks) {
        xwork_task_snapshot* copy = xworkTaskSnapshotRef(tasks);
        xworkTaskSnapshotRelease(tasks);
        if (!copy || xworkTaskSnapshotCount(copy)) result = 9;
        if (copy) xworkTaskSnapshotRelease(copy);
    }
    if (events) {
        xwork_event_snapshot* copy = xworkEventSnapshotRef(events);
        xworkEventSnapshotRelease(events);
        if (!copy || xworkEventSnapshotCount(copy) || xworkEventSnapshotNextCursor(copy) ||
            xworkEventSnapshotLatestId(copy) || xworkEventSnapshotDroppedCount(copy) ||
            xworkEventSnapshotHistoryLost(copy)) result = 10;
        if (copy) xworkEventSnapshotRelease(copy);
    }
    return result;
}
