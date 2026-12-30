#ifndef XLANG_XWORK_DATA_H
#define XLANG_XWORK_DATA_H

#include "xlang_xwork.h"
#include "xlang_xwork_artifacts.h"
#include "xlang_xwork_mcp.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6WorkErrorPolicy;
#define xl6WorkResetError xworkErrorInit
static inline void xl6WorkDropError(xwork_error* issue) { (void)issue; }
static inline const char* xl6WorkErrorMessage(const xwork_error* issue) { return issue->sMessage; }

static inline void xl6WorkCopyModelError(const xwork_error* issue, xllm_error* output)
{
    *output = issue->tModelError;
}

/* Use the existing nullable output factory for owned pointer results.
 * Null preserves the provider diagnostic. Each success owes one Release. */
#define xl6WorkOpenDefault xl6WorkOpen
int xl6WorkOpen(const xwork_runtime_config* limits, xwork_error* issue, xwork_runtime** output);

static inline int xl6WorkCatalog(xwork_runtime* runtime, xwork_tool_catalog** output)
{
    *output = xworkRuntimeToolCatalogSnapshot(runtime);
    return 0;
}

static inline int xl6WorkTasks(xwork_runtime* runtime, uint64_t owner, xwork_error* issue, xwork_task_snapshot** output)
{
    *output = xworkRuntimeTaskSnapshot(runtime, owner, issue);
    return 0;
}

static inline int xl6WorkEvents(xwork_runtime* runtime, uint64_t after, size_t limit, xwork_error* issue,
                                xwork_event_snapshot** output)
{
    *output = xworkRuntimeEventSnapshot(runtime, after, limit, issue);
    return 0;
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkRuntimePolicy;
static inline int xl6WorkRetainRuntime(xwork_runtime* item, xwork_runtime** output)
{
    *output = xworkRuntimeRef(item);
    return 0;
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkToolCatalogPolicy;
static inline int xl6WorkRetainToolCatalog(xwork_tool_catalog* item, xwork_tool_catalog** output)
{
    *output = xworkToolCatalogRef(item);
    return 0;
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkTaskSnapshotPolicy;
static inline int xl6WorkRetainTaskSnapshot(xwork_task_snapshot* item, xwork_task_snapshot** output)
{
    *output = xworkTaskSnapshotRef(item);
    return 0;
}

extern const XL6_ForeignViewDescriptorV1 xl6WorkEventSnapshotPolicy;
static inline int xl6WorkRetainEventSnapshot(xwork_event_snapshot* item, xwork_event_snapshot** output)
{
    *output = xworkEventSnapshotRef(item);
    return 0;
}

typedef struct XL6WorkTaskCreation {
    uint64_t taskId;
    bool created;
} XL6WorkTaskCreation;

typedef struct XL6WorkTaskStrings {
    const char* label;
    const char* session;
    const char* notify;
    const char* schedule;
} XL6WorkTaskStrings;

extern const XL6_ForeignViewDescriptorV1 xl6WorkScheduledPolicy;
static inline void xl6WorkDropScheduled(xwork_scheduled_task_config* config) { (void)config; }

/* The four string pointers are borrowed only for this synchronous call.
 * The provider copies its own metadata. Never leave a pointer in config. */
static inline XL6WorkTaskCreation xl6WorkCreateTask(xwork_runtime* runtime, xwork_scheduled_task_config* config,
                                                    xwork_error* issue, const XL6WorkTaskStrings* text)
{
    XL6WorkTaskCreation result = {0};
    config->sLabel = text->label;
    config->sOwnerSession = text->session;
    config->sNotify = text->notify;
    config->sScheduleId = text->schedule;
    result.created = xworkRuntimeCreateScheduledTask(runtime, config, &result.taskId, issue);
    config->sLabel = config->sOwnerSession = config->sNotify = config->sScheduleId = NULL;
    return result;
}

#define xl6WorkFinishEmpty xworkRuntimeFinishScheduledTask

/* TaskAt/Find copy all scalar fields but lend their strings. Keep the
 * snapshot alongside the output. Failed lookups leave the last row intact. */
typedef struct XL6WorkTaskInfo {
    xwork_task_info value;
    xwork_task_snapshot* owner;
} XL6WorkTaskInfo;

extern const XL6_ForeignViewDescriptorV1 xl6WorkTaskInfoPolicy;

static inline void xl6WorkInfoInit(XL6WorkTaskInfo* info)
{
    xworkTaskInfoInit(&info->value);
    info->owner = NULL;
}

static inline void xl6WorkDropTaskInfo(XL6WorkTaskInfo* info) { (void)info; }

static inline XL6WorkTaskCreation xl6WorkRestoreTask(xwork_runtime* runtime, const XL6WorkTaskInfo* info,
                                                     xwork_error* issue)
{
    XL6WorkTaskCreation result = {0};
    result.created = xworkRuntimeRestoreTask(runtime, &info->value, &result.taskId, issue);
    return result;
}

/* These projections copy only scalar fields. Strings and provider-owned
 * buffers remain on the snapshot, including on a failed lookup. */
typedef struct XL6WorkTaskStatus {
    bool ok;
    uint64_t taskId;
    uint32_t kind;
    uint32_t state;
    uint64_t revision;
} XL6WorkTaskStatus;

static inline XL6WorkTaskStatus xl6WorkTaskStatus(const xwork_task_info* info)
{
    return (XL6WorkTaskStatus){true, info->uTaskId, info->eKind, info->eState, info->uRevision};
}

static inline XL6WorkTaskStatus xl6WorkTaskStatusAt(const xwork_task_snapshot* snapshot, size_t index)
{
    xwork_task_info info;
    if (!xworkTaskSnapshotTaskAt(snapshot, index, &info)) return (XL6WorkTaskStatus){0};
    return xl6WorkTaskStatus(&info);
}

static inline XL6WorkTaskStatus xl6WorkTaskStatusOf(const xwork_task_snapshot* snapshot, uint64_t id)
{
    xwork_task_info info;
    if (!xworkTaskSnapshotFind(snapshot, id, &info)) return (XL6WorkTaskStatus){0};
    return xl6WorkTaskStatus(&info);
}

typedef struct XL6WorkEventSummary {
    bool ok;
    uint64_t eventId;
    uint32_t kind;
    uint64_t taskId;
    uint32_t taskEvent;
    uint32_t taskKind;
    uint32_t taskState;
    uint64_t taskRevision;
} XL6WorkEventSummary;

static inline XL6WorkEventSummary xl6WorkEventSummaryAt(const xwork_event_snapshot* snapshot, size_t index)
{
    xwork_event event;
    if (!xworkEventSnapshotAt(snapshot, index, &event)) return (XL6WorkEventSummary){0};
    return (XL6WorkEventSummary){true, event.uEventId, event.eKind, event.uTaskId,
        event.eTaskEvent, event.eTaskKind, event.eTaskState, event.uTaskRevision};
}

static inline bool xl6WorkTaskAt(xwork_task_snapshot* snapshot, size_t index, XL6WorkTaskInfo* info)
{
    if (info->owner == snapshot)
        return xworkTaskSnapshotTaskAt(snapshot, index, &info->value);
    xwork_task_snapshot* held = xworkTaskSnapshotRef(snapshot);
    if (!held) return false;
    if (!xworkTaskSnapshotTaskAt(snapshot, index, &info->value)) {
        xworkTaskSnapshotRelease(held);
        return false;
    }
    if (info->owner) xworkTaskSnapshotRelease(info->owner);
    info->owner = held;
    return true;
}

static inline bool xl6WorkFind(xwork_task_snapshot* snapshot, uint64_t id, XL6WorkTaskInfo* info)
{
    if (info->owner == snapshot)
        return xworkTaskSnapshotFind(snapshot, id, &info->value);
    xwork_task_snapshot* held = xworkTaskSnapshotRef(snapshot);
    if (!held) return false;
    if (!xworkTaskSnapshotFind(snapshot, id, &info->value)) {
        xworkTaskSnapshotRelease(held);
        return false;
    }
    if (info->owner) xworkTaskSnapshotRelease(info->owner);
    info->owner = held;
    return true;
}

#define XL6_WORK_INFO_GET(label, type, field)                                      \
    static inline type xl6WorkInfo##label(const XL6WorkTaskInfo* info)             \
    {                                                                                \
        return info->value.field;                                                    \
    }

XL6_WORK_INFO_GET(Size, uint32_t, uSize)
XL6_WORK_INFO_GET(AbiVersion, uint32_t, uAbiVersion)
XL6_WORK_INFO_GET(TaskId, uint64_t, uTaskId)
XL6_WORK_INFO_GET(OwnerAgentId, uint64_t, uOwnerAgentId)
XL6_WORK_INFO_GET(OwnerRunId, uint64_t, uOwnerRunId)
XL6_WORK_INFO_GET(ParentTaskId, uint64_t, uParentTaskId)
XL6_WORK_INFO_GET(Kind, xwork_task_kind, eKind)
XL6_WORK_INFO_GET(State, xwork_task_state, eState)
XL6_WORK_INFO_GET(Revision, uint64_t, uRevision)
XL6_WORK_INFO_GET(CreatedAtUs, int64_t, iCreatedAtUs)
XL6_WORK_INFO_GET(StartedAtUs, int64_t, iStartedAtUs)
XL6_WORK_INFO_GET(EndedAtUs, int64_t, iEndedAtUs)
XL6_WORK_INFO_GET(ScheduledAtUs, int64_t, iScheduledAtUs)
XL6_WORK_INFO_GET(ExitStatusValid, bool, bExitStatusValid)
XL6_WORK_INFO_GET(ExitCode, int32_t, iExitCode)
XL6_WORK_INFO_GET(ExitSignal, int32_t, iExitSignal)
XL6_WORK_INFO_GET(StopReason, int32_t, iStopReason)
XL6_WORK_INFO_GET(NoticeTaken, bool, bNoticeTaken)
XL6_WORK_INFO_GET(OwnerSession, const char*, sOwnerSession)
XL6_WORK_INFO_GET(Label, const char*, sLabel)
XL6_WORK_INFO_GET(Notify, const char*, sNotify)
XL6_WORK_INFO_GET(ScheduleId, const char*, sScheduleId)
XL6_WORK_INFO_GET(ScheduleGeneration, uint64_t, uScheduleGeneration)
#undef XL6_WORK_INFO_GET

extern const XL6_ForeignViewDescriptorV1 xl6WorkTaskOutputPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6WorkTaskEventsPolicy;
#define xl6WorkResetOutput xworkTaskOutputUnit

/* A retained byte window can begin or end inside a UTF-8 character. */
static inline void xl6WorkStdout(const xwork_task_output* output, xbytesview* data)
{
    *data = (xbytesview){output->iStdoutSize ? output->pStdout : (const uint8_t*)"", output->iStdoutSize};
}

static inline void xl6WorkStderr(const xwork_task_output* output, xbytesview* data)
{
    *data = (xbytesview){output->iStderrSize ? output->pStderr : (const uint8_t*)"", output->iStderrSize};
}

static inline void xl6WorkResult(const xwork_task_output* output, xbytesview* data)
{
    *data = (xbytesview){output->iResultSize ? (const uint8_t*)output->sResult : (const uint8_t*)"", output->iResultSize};
}

/* A task retains at most sixteen events in this revision. The package
 * audit checks the producer's actual ring size before staging. */
typedef struct XL6WorkTaskEvents {
    size_t count;
    uint64_t nextRevision;
    bool historyLost;
    xwork_task_event items[16];
} XL6WorkTaskEvents;

static inline void xl6WorkEventsInit(XL6WorkTaskEvents* output)
{
    output->count = 0;
    output->nextRevision = 0;
    output->historyLost = false;
}

static inline void xl6WorkDropEvents(XL6WorkTaskEvents* output) { (void)output; }

static inline bool xl6WorkReadEvents(xwork_runtime* runtime, uint64_t id, uint64_t after, XL6WorkTaskEvents* output,
                                     size_t capacity, xwork_error* issue)
{
    const size_t bound = sizeof(output->items) / sizeof(output->items[0]);
    return xworkRuntimeReadTaskEvents(runtime, id, after, output->items, capacity > bound ? bound : capacity,
                                      &output->count, &output->nextRevision, &output->historyLost, issue);
}

static inline int xl6WorkTaskEventAt(const XL6WorkTaskEvents* output, size_t index, xwork_task_event* event)
{
    if (index >= output->count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *event = output->items[index];
    return 1;
}

typedef struct XL6WorkTaskWait {
    int result;
    uint64_t completedTaskId;
} XL6WorkTaskWait;

#define xl6WorkWaitDefault xl6WorkWait
int xl6WorkWait(xwork_runtime* runtime, const uint64_t* ids, size_t count, unsigned int mode, uint64_t deadline,
                xvalue* token, xwork_error* issue, XL6WorkTaskWait* output);

typedef struct XL6WorkEvent {
    xwork_event value;
    xwork_event_snapshot* owner;
} XL6WorkEvent;

extern const XL6_ForeignViewDescriptorV1 xl6WorkEventPolicy;
static inline void xl6WorkEventInit(XL6WorkEvent* event) { *event = (XL6WorkEvent){0}; }
static inline void xl6WorkDropEvent(XL6WorkEvent* event) { (void)event; }

static inline bool xl6WorkEventAt(xwork_event_snapshot* snapshot, size_t index, XL6WorkEvent* event)
{
    if (event->owner == snapshot)
        return xworkEventSnapshotAt(snapshot, index, &event->value);
    xwork_event_snapshot* held = xworkEventSnapshotRef(snapshot);
    if (!held) return false;
    if (!xworkEventSnapshotAt(snapshot, index, &event->value)) {
        xworkEventSnapshotRelease(held);
        return false;
    }
    if (event->owner) xworkEventSnapshotRelease(event->owner);
    event->owner = held;
    return true;
}

static inline bool xl6WorkEventHasText(const XL6WorkEvent* event) { return event->value.sText != NULL; }
static inline void xl6WorkEventText(const XL6WorkEvent* event, xbytesview* text)
{
    const char* p = event->value.sText;
    *text = (xbytesview){(const uint8_t*)(p ? p : ""), p ? event->value.iTextLength : 0};
}

static inline void xl6WorkEventStats(const XL6WorkEvent* event, xllm_session_stats* output)
{
    *output = event->value.tSessionStats;
}

static inline void xl6WorkEventQuality(const XL6WorkEvent* event, xllm_compaction_quality* output)
{
    *output = event->value.tCompactionQuality;
}

#define XL6_WORK_EVENT_GET(label, type, field)                                     \
    static inline type xl6WorkEvent##label(const XL6WorkEvent* event)             \
    {                                                                                \
        return event->value.field;                                                   \
    }

XL6_WORK_EVENT_GET(Kind, xwork_event_kind, eKind)
XL6_WORK_EVENT_GET(AgentTurn, uint64_t, uAgentTurn)
XL6_WORK_EVENT_GET(AgentDepth, uint32_t, uAgentDepth)
XL6_WORK_EVENT_GET(DelegationId, uint64_t, uDelegationId)
XL6_WORK_EVENT_GET(ParentAgentTurn, uint64_t, uParentAgentTurn)
XL6_WORK_EVENT_GET(TextLength, size_t, iTextLength)
XL6_WORK_EVENT_GET(ToolName, const char*, sToolName)
XL6_WORK_EVENT_GET(ToolCallId, const char*, sToolCallId)
XL6_WORK_EVENT_GET(ArtifactPath, const char*, sArtifactPath)
XL6_WORK_EVENT_GET(Model, const char*, sModel)
XL6_WORK_EVENT_GET(ProviderRequestId, const char*, sProviderRequestId)
XL6_WORK_EVENT_GET(ProviderCode, const char*, sProviderCode)
XL6_WORK_EVENT_GET(ProviderMessage, const char*, sProviderMessage)
XL6_WORK_EVENT_GET(FinishReason, const char*, sFinishReason)
XL6_WORK_EVENT_GET(RequestFingerprint, const char*, sRequestFingerprint)
XL6_WORK_EVENT_GET(MessageCount, size_t, iMessageCount)
XL6_WORK_EVENT_GET(ToolDefinitionCount, size_t, iToolDefinitionCount)
XL6_WORK_EVENT_GET(ResponseToolCallCount, size_t, iResponseToolCallCount)
XL6_WORK_EVENT_GET(MaxOutputTokens, uint32_t, uMaxOutputTokens)
XL6_WORK_EVENT_GET(HttpStatus, uint32_t, uHttpStatus)
XL6_WORK_EVENT_GET(ModelErrorCode, xllm_error_code, eModelErrorCode)
XL6_WORK_EVENT_GET(Success, bool, bSuccess)
XL6_WORK_EVENT_GET(CompactionAttempt, uint32_t, uCompactionAttempt)
XL6_WORK_EVENT_GET(ParentRunId, uint64_t, uParentRunId)
XL6_WORK_EVENT_GET(SchemaVersion, uint32_t, uSchemaVersion)
XL6_WORK_EVENT_GET(EventId, uint64_t, uEventId)
XL6_WORK_EVENT_GET(OccurredAtUs, int64_t, iOccurredAtUs)
XL6_WORK_EVENT_GET(AgentId, uint64_t, uAgentId)
XL6_WORK_EVENT_GET(RunId, uint64_t, uRunId)
XL6_WORK_EVENT_GET(TaskId, uint64_t, uTaskId)
XL6_WORK_EVENT_GET(ArtifactId, uint64_t, uArtifactId)
XL6_WORK_EVENT_GET(Effects, xwork_tool_effects, uEffects)
XL6_WORK_EVENT_GET(EffectApplied, bool, bEffectApplied)
XL6_WORK_EVENT_GET(TextTruncated, bool, bTextTruncated)
XL6_WORK_EVENT_GET(MetadataTruncated, bool, bMetadataTruncated)
XL6_WORK_EVENT_GET(OriginalTextLength, size_t, iOriginalTextLength)
XL6_WORK_EVENT_GET(TaskEvent, uint32_t, eTaskEvent)
XL6_WORK_EVENT_GET(TaskKind, uint32_t, eTaskKind)
XL6_WORK_EVENT_GET(TaskState, uint32_t, eTaskState)
XL6_WORK_EVENT_GET(TaskRevision, uint64_t, uTaskRevision)
XL6_WORK_EVENT_GET(RecoveryAction, uint32_t, eRecoveryAction)
XL6_WORK_EVENT_GET(RecoveryAutomatic, bool, bRecoveryAutomatic)
XL6_WORK_EVENT_GET(RecoveryUncertain, bool, bRecoveryUncertain)
XL6_WORK_EVENT_GET(UserMessageSequence, uint64_t, uUserMessageSequence)
XL6_WORK_EVENT_GET(Usage, xllm_usage, tUsage)
XL6_WORK_EVENT_GET(DiagnosticAttemptCount, unsigned int, tDiagnostics.uAttemptCount)
XL6_WORK_EVENT_GET(DiagnosticMaxAttempts, unsigned int, tDiagnostics.uMaxAttempts)
XL6_WORK_EVENT_GET(DiagnosticRetryAfterMs, unsigned int, tDiagnostics.uRetryAfterMs)
XL6_WORK_EVENT_GET(DiagnosticRetryable, bool, tDiagnostics.bRetryable)
XL6_WORK_EVENT_GET(DiagnosticRetryExhausted, bool, tDiagnostics.bRetryExhausted)
XL6_WORK_EVENT_GET(DiagnosticResponseStarted, bool, tDiagnostics.bResponseStarted)
XL6_WORK_EVENT_GET(DiagnosticModelDataDelivered, bool, tDiagnostics.bModelDataDelivered)
XL6_WORK_EVENT_GET(DiagnosticReusedConnection, bool, tDiagnostics.bReusedConnection)
XL6_WORK_EVENT_GET(DiagnosticContextAttached, bool, tDiagnostics.bContextAttached)
XL6_WORK_EVENT_GET(DiagnosticToolCallDropped, bool, tDiagnostics.bToolCallDropped)
XL6_WORK_EVENT_GET(DiagnosticOpenDraft, bool, tDiagnostics.bOpenDraft)
XL6_WORK_EVENT_GET(DiagnosticTransportStatus, int, tDiagnostics.iTransportStatus)
XL6_WORK_EVENT_GET(DiagnosticSystemError, int, tDiagnostics.iSystemError)
XL6_WORK_EVENT_GET(DiagnosticStartedMs, uint64_t, tDiagnostics.uStartedMs)
XL6_WORK_EVENT_GET(DiagnosticConnectedMs, uint64_t, tDiagnostics.uConnectedMs)
XL6_WORK_EVENT_GET(DiagnosticRequestSentMs, uint64_t, tDiagnostics.uRequestSentMs)
XL6_WORK_EVENT_GET(DiagnosticFirstByteMs, uint64_t, tDiagnostics.uFirstByteMs)
XL6_WORK_EVENT_GET(DiagnosticFirstTokenMs, uint64_t, tDiagnostics.uFirstTokenMs)
XL6_WORK_EVENT_GET(DiagnosticHeadersMs, uint64_t, tDiagnostics.uHeadersMs)
XL6_WORK_EVENT_GET(DiagnosticCompletedMs, uint64_t, tDiagnostics.uCompletedMs)
XL6_WORK_EVENT_GET(DiagnosticConnectDurationMs, uint64_t, tDiagnostics.uConnectDurationMs)
XL6_WORK_EVENT_GET(DiagnosticTimeToFirstByteMs, uint64_t, tDiagnostics.uTimeToFirstByteMs)
XL6_WORK_EVENT_GET(DiagnosticTransferDurationMs, uint64_t, tDiagnostics.uTransferDurationMs)
XL6_WORK_EVENT_GET(DiagnosticTotalDurationMs, uint64_t, tDiagnostics.uTotalDurationMs)
XL6_WORK_EVENT_GET(DiagnosticRequestBytes, uint64_t, tDiagnostics.uRequestBytes)
XL6_WORK_EVENT_GET(DiagnosticResponseBodyBytes, uint64_t, tDiagnostics.uResponseBodyBytes)
XL6_WORK_EVENT_GET(DiagnosticContextDeadlineMs, uint64_t, tDiagnostics.uContextDeadlineMs)
XL6_WORK_EVENT_GET(DiagnosticEffectiveTimeoutMs, uint64_t, tDiagnostics.uEffectiveTimeoutMs)
XL6_WORK_EVENT_GET(DiagnosticTransportError, const char*, tDiagnostics.sTransportError)
XL6_WORK_EVENT_GET(DiagnosticTransportPhase, const char*, tDiagnostics.sTransportPhase)
XL6_WORK_EVENT_GET(DiagnosticContextStatus, const char*, tDiagnostics.sContextStatus)
XL6_WORK_EVENT_GET(DiagnosticDialect, const char*, tDiagnostics.sDialect)
XL6_WORK_EVENT_GET(DiagnosticIdempotencyKeyPresent, bool, tDiagnostics.bIdempotencyKeyPresent)
XL6_WORK_EVENT_GET(DiagnosticLastProgressKind, uint8_t, tDiagnostics.uLastProgressKind)
XL6_WORK_EVENT_GET(DiagnosticResponseStatus, uint16_t, tDiagnostics.uResponseStatus)
XL6_WORK_EVENT_GET(DiagnosticLastProgressMs, uint32_t, tDiagnostics.uLastProgressMs)
#undef XL6_WORK_EVENT_GET

#endif
