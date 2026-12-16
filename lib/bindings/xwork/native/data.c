#include "xlang_xwork_schedule.h"
#include <__xl_runtime/xl6_native_handle.h>

static bool freeRecord(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkErrorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.error", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyRuntime(void* raw)
{
    xworkRuntimeRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkRuntimePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.runtime", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRuntime, .DestroyUnadopted = destroyRuntime
};

static bool destroyToolCatalog(void* raw)
{
    xworkToolCatalogRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolCatalogPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-catalog", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolCatalog, .DestroyUnadopted = destroyToolCatalog
};

static bool destroyTaskSnapshot(void* raw)
{
    xworkTaskSnapshotRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyTaskSnapshot, .DestroyUnadopted = destroyTaskSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool destroyEventSnapshot(void* raw)
{
    xworkEventSnapshotRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkEventSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.event-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyEventSnapshot, .DestroyUnadopted = destroyEventSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6WorkScheduledPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.scheduled-task-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyTaskInfo(void* raw)
{
    XL6WorkTaskInfo* info = raw;
    if (info->owner) xworkTaskSnapshotRelease(info->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyTaskInfo, .DestroyUnadopted = destroyTaskInfo
};

static bool destroyOutput(void* raw)
{
    xworkTaskOutputUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkTaskOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyOutput, .DestroyUnadopted = destroyOutput
};

const XL6_ForeignViewDescriptorV1 xl6WorkTaskEventsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.task-events", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

int xl6WorkWait(xwork_runtime* runtime, const uint64_t* ids, size_t count, unsigned int mode, uint64_t deadline,
                xvalue* token, xwork_error* issue, XL6WorkTaskWait* output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return 0;
    }
    output->result = xworkRuntimeWaitTasks(runtime, ids, count, mode, deadline, token ? access.raw : NULL,
                                           &output->completedTaskId, issue);
    return !token || xl6NativeHandleAccessEndV1(&access);
}

static bool destroyEvent(void* raw)
{
    XL6WorkEvent* event = raw;
    if (event->owner) xworkEventSnapshotRelease(event->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkEventPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.runtime-event", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyEvent, .DestroyUnadopted = destroyEvent
};

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyScheduleInfo(void* raw)
{
    XL6WorkScheduleInfo* output = raw;
    if (output->owner) xworkRuntimeRelease(output->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyScheduleInfo, .DestroyUnadopted = destroyScheduleInfo
};

static bool destroyScheduleClaim(void* raw)
{
    XL6WorkScheduleClaim* output = raw;
    if (output->owner) xworkRuntimeRelease(output->owner);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkScheduleClaimPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.schedule-claim", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyScheduleClaim, .DestroyUnadopted = destroyScheduleClaim
};

static bool destroyToolOutput(void* raw)
{
    xworkToolOutputUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolOutput, .DestroyUnadopted = destroyToolOutput
};

static bool destroyFileScope(void* raw)
{
    xworkFileScopeRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkFileScopePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.file-scope", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyFileScope, .DestroyUnadopted = destroyFileScope,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool destroyArtifactStore(void* raw)
{
    xworkArtifactStoreRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkArtifactStorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.artifact-store", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyArtifactStore, .DestroyUnadopted = destroyArtifactStore
};

const XL6_ForeignViewDescriptorV1 xl6WorkProcessOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.process-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyProcessOutput(void* raw)
{
    xworkProcessOutputDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkProcessOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.process-output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyProcessOutput, .DestroyUnadopted = destroyProcessOutput
};

static bool destroyOutputSnapshot(void* raw)
{
    xrtValueRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkOutputSnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.output-snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyOutputSnapshot, .DestroyUnadopted = destroyOutputSnapshot
};
