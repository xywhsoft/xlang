#include "xlang_xwork_schedule.h"
#include "xlang_xwork_catalog.h"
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

const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.definition-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyDefinition(void* raw)
{
    xworkAgentDefinitionRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkAgentDefinitionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.definition", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyDefinition, .DestroyUnadopted = destroyDefinition,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6WorkAgentOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

static bool destroyAgent(void* raw)
{
    XL6WorkAgent* agent = raw;
    if (agent->native) xworkAgentDestroy(agent->native);
    if (agent->client) xl6XllmReleaseClient(agent->client);
    if (agent->session && !xl6ForeignViewReleaseV1(agent->session) && !xrtGetError())
        xrtSetErrorKind(XERR_STATE);
    xrtFree(agent);
    return true;
}

void xl6WorkDropAgent(XL6WorkAgent* agent)
{
    if (agent) (void)destroyAgent(agent);
}

static bool traceAgent(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6WorkAgent* agent = raw;
    return visit(xl6ForeignViewOwnershipV1(agent->session), context) &&
           xl6XllmTraceClient(agent->client, visit, context);
}

static bool agentBusy(const void* raw)
{
    return ((const XL6WorkAgent*)raw)->active != 0;
}

static bool beginAgent(void* raw, void* storage)
{
    XL6WorkAgent* agent = raw;
    XL6WorkAgentScope* scope = storage;
    if (agent->active == SIZE_MAX) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6ForeignViewCallBeginV1(agent->session, &scope->writer, NULL, 0)) return false;
    ++agent->active;
    scope->agent = agent;
    return true;
}

static bool endAgent(void* storage)
{
    XL6WorkAgentScope* scope = storage;
    bool ok = xl6ForeignViewCallEndV1(&scope->writer);
    --scope->agent->active;
    return ok;
}

const XL6_ForeignViewDescriptorV1 xl6WorkAgentPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent", .watchAlignment = 1,
    .callBytes = sizeof(XL6WorkAgentScope), .callAlignment = _Alignof(XL6WorkAgentScope),
    .Busy = agentBusy, .CallBegin = beginAgent, .CallEnd = endAgent, .TraceRaw = traceAgent,
    .Destroy = destroyAgent, .DestroyUnadopted = destroyAgent,
    /* Destruction never touches the borrowed writer. It must still work
     * after an explicit Session.close() made method entry fail. */
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

const XL6_ForeignViewDescriptorV1 xl6WorkAgentConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.agent-config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};

typedef struct AgentInputs {
    XL6_ForeignViewCallV1 call;
    XL6_NativeHandleAccessV1 access;
    XL6WorkAgent* agent;
} AgentInputs;

static bool prepareAgent(AgentInputs* inputs, XL6_ForeignView* session, XL6XllmClient* client, xvalue* token)
{
    if (!xl6ForeignViewCallBeginV1(session, &inputs->call, NULL, 0)) return false;
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                                         XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &inputs->access)) {
            (void)xl6ForeignViewCallEndV1(&inputs->call);
            return false;
        }
    }
    XL6WorkAgent* agent = xrtCalloc(1, sizeof(*agent));
    if (agent && (agent->session = xl6ForeignViewRetainV1(session)) &&
        (!client || xl6XllmRetainClient(client))) {
        agent->client = client;
        inputs->agent = agent;
        return true;
    }
    xl6WorkDropAgent(agent);
    if (token) (void)xl6NativeHandleAccessEndV1(&inputs->access);
    (void)xl6ForeignViewCallEndV1(&inputs->call);
    return false;
}

static int publishAgent(AgentInputs* inputs, xvalue* token, XL6WorkAgent** output)
{
    bool ok = !token || xl6NativeHandleAccessEndV1(&inputs->access);
    if (!xl6ForeignViewCallEndV1(&inputs->call)) ok = false;
    if (ok && inputs->agent->native) *output = inputs->agent;
    else xl6WorkDropAgent(inputs->agent);
    return ok ? 0 : -1;
}

/* Construction may invoke a session hook. Place borrowed pointers in a
 * stack record to keep the caller's configuration reusable in that hook. */
int xl6WorkAgentCreateBound(xwork_runtime* runtime, xwork_agent_definition* def,
                            const xwork_agent_options* options, XL6_ForeignView* session,
                            xwork_error* issue, const XL6WorkAgentPaths* paths,
                            XL6XllmClient* client, xwork_artifact_store* store,
                            xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    AgentInputs inputs = {0};
    if (!prepareAgent(&inputs, session, client, token)) return -1;
    xwork_agent_options local = *options;
    local.pSession = inputs.call.raw;
    local.pClient = client ? client->native : NULL;
    local.pCancel = token ? inputs.access.raw : NULL;
    local.pArtifactStore = store;
    local.sWorkspaceRoot = paths->workspace;
    local.sSessionPath = paths->sessionPath;
    local.sArtifactDirectory = paths->artifacts;
    inputs.agent->native = xworkAgentCreateWithRuntime(runtime, def, &local, issue);
    return publishAgent(&inputs, token, output);
}

int xl6WorkAgentCreate(const xwork_agent_config* config, XL6_ForeignView* session,
                       xwork_error* issue, const XL6WorkAgentText* text,
                       XL6XllmClient* client, xwork_artifact_store* store,
                       xvalue* token, XL6WorkAgent** output)
{
    *output = NULL;
    AgentInputs inputs = {0};
    if (!prepareAgent(&inputs, session, client, token)) return -1;
    xwork_agent_config local = *config;
    local.pSession = inputs.call.raw;
    local.pClient = client ? client->native : NULL;
    local.pCancel = token ? inputs.access.raw : NULL;
    local.pArtifactStore = store;
    local.sWorkspaceRoot = text->workspace;
    local.sSystemPrompt = text->prompt;
    local.sSessionPath = text->sessionPath;
    local.sArtifactDirectory = text->artifacts;
    local.sModel = text->model;
    local.sReasoningEffort = text->effort;
    inputs.agent->native = xworkAgentCreate(&local, issue);
    return publishAgent(&inputs, token, output);
}

static bool destroyToolInfo(void* raw)
{
    xl6WorkDropToolInfo(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6WorkToolInfoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-info", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyToolInfo, .DestroyUnadopted = destroyToolInfo
};

const XL6_ForeignViewDescriptorV1 xl6WorkToolConcurrencyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xwork.tool-concurrency", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = freeRecord, .DestroyUnadopted = freeRecord
};
