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

static bool scheduleCycle(int scenario)
{
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_schedule_config config;
    xworkScheduleConfigInit(&config);
    config.sScheduleId = "books";
    config.sLabel = "book";
    config.eFrequency = XWORK_SCHEDULE_MINUTELY;
    config.iStartAtUs = 1000000;
    if (scenario == 8) {
        int64_t next;
        bool found;
        return xworkScheduleNextOccurrence(&config, config.iStartAtUs, &next, &found, &issue)
               && found && next == 61000000;
    }
    xwork_runtime* runtime = xworkRuntimeCreate(NULL, &issue);
    if (!runtime) return false;
    bool ok = false;
    if (!xworkRuntimeRegisterSchedule(runtime, &config, &issue)) goto done;
    if (scenario == 9) {
        ok = xworkRuntimeScheduleCount(runtime) == 1;
    } else if (scenario == 10 || scenario == 11) {
        xwork_schedule_claim claim;
        xworkScheduleClaimInit(&claim);
        int64_t wake;
        bool found;
        if (!xworkRuntimeClaimDueSchedule(runtime, scenario == 10 ? 1 : config.iStartAtUs,
                                         &claim, &found, &wake, &issue)) goto done;
        if (scenario == 10) ok = !found && wake == 1000000;
        else ok = found && wake == 61000000 && claim.iOccurrenceAtUs == 1000000 &&
                  xworkRuntimeFinishScheduledTask(runtime, claim.uTaskId, XWORK_RESULT_OK, NULL, &issue) &&
                  xworkRuntimeReleaseTask(runtime, claim.uTaskId, &issue);
    } else {
        xwork_schedule_info info;
        xworkScheduleInfoInit(&info);
        if (!xworkRuntimeScheduleGetInfo(runtime, "books", &info)) goto done;
        if (scenario == 12) {
            uint64_t prev = info.uGeneration;
            config.sLabel = "changed";
            ok = xworkRuntimeReplaceSchedule(runtime, &config, &issue) &&
                 xworkRuntimeScheduleAt(runtime, 0, &info) && info.uGeneration != prev &&
                 xworkRuntimeRevertScheduleReplacement(runtime, "books", info.uGeneration, prev, &issue);
        } else {
            xwork_runtime* target = xworkRuntimeCreate(NULL, &issue);
            if (!target) goto done;
            ok = xworkRuntimeRestoreSchedule(target, &info, &issue) &&
                 xworkRuntimeScheduleAt(target, 0, &info) && info.iNextOccurrenceAtUs == 1000000;
            xworkRuntimeRelease(target);
        }
    }
done:
    xworkRuntimeRelease(runtime);
    return ok;
}

static bool toolCycle(int scenario)
{
    xwork_tool_output output;
    xworkToolOutputInit(&output);
    bool ok;
    if (scenario == 14) {
        ok = xworkToolOutputSet(&output, true, "book") && output.bSuccess &&
             output.sContent && xrtUtf8Count(xrtStrView(output.sContent)) == 4;
    } else {
        const unsigned char data[] = {'a', 0, 'b'};
        ok = xworkToolOutputSetImage(&output, data, sizeof(data), "image/png") &&
             output.iImageSize == 3 && !memcmp(output.pImageBytes, data, 3);
    }
    xworkToolOutputUnit(&output);
    return ok;
}

static bool scopeCycle(void)
{
    xwork_file_scope* first = xworkFileScopeCreate(false);
    if (!first) return false;
    xwork_file_scope* held = xworkFileScopeRef(first);
    xworkFileScopeSetExternal(first, true);
    xworkFileScopeRelease(first);
    if (!held) return false;
    bool ok = xworkFileScopeExternal(held);
    xworkFileScopeRelease(held);
    return ok;
}

static bool storeCycle(void)
{
    xwork_error issue;
    xworkErrorInit(&issue);
    xroot root = xrtRootOpen(".");
    if (!root) return false;
    xwork_artifact_store* store = xworkArtifactStoreCreate(root, &issue);
    xrtRootClose(root);
    if (!store) return false;
    xwork_artifact_store* held = xworkArtifactStoreRef(store);
    xworkArtifactStoreRelease(store);
    if (!held) return false;
    xworkArtifactStoreRelease(held);
    return true;
}

static bool outputCycle(int scenario)
{
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_process_output_options options;
    xworkProcessOutputOptionsInit(&options);
    xwork_process_output* out = xworkProcessOutputCreate(&options, &issue);
    if (!out) return false;
    bool ok = xworkProcessOutputWrite(out, false, "book", 4) &&
              xworkProcessOutputWrite(out, true, "err", 3);
    xworkProcessOutputFinish(out);
    if (ok && scenario != 18) {
        xvalue* page = xworkProcessOutputSnapshot(out, scenario == 20);
        if (!page) ok = false;
        else {
            bool complete = false;
            uint64 bytes = 0;
            ok = xrtValueGetBool(xrtValueObjectGet(page, XRT_STR_LITERAL("output_complete")), &complete) &&
                 complete;
            const xvalue* stream = xrtValueObjectGet(page, XRT_STR_LITERAL("stdout"));
            ok = ok && xrtValueGetUInt(xrtValueObjectGet(stream, XRT_STR_LITERAL("bytes")), &bytes) &&
                 bytes == 4;
            if (ok && scenario == 20) {
                xstrview text;
                stream = xrtValueObjectGet(page, XRT_STR_LITERAL("stdout"));
                ok = xrtValueGetString(xrtValueObjectGet(stream, XRT_STR_LITERAL("text")), &text) &&
                     xrtUtf8Count(text) == 4;
            }
            xrtValueRelease(page);
        }
    }
    xworkProcessOutputDestroy(out);
    return ok;
}

static bool definitionCycle(void)
{
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_agent_definition_config config;
    xworkAgentDefinitionConfigInit(&config);
    config.sId = "books";
    config.sSystemPrompt = "book";
    xwork_agent_definition* def = xworkAgentDefinitionCreate(&config, &issue);
    if (!def) return false;
    xwork_agent_definition* copy = xworkAgentDefinitionRef(def);
    xworkAgentDefinitionRelease(def);
    if (!copy) return false;
    xworkAgentDefinitionRelease(copy);
    return true;
}

/* Both paths begin with a new empty session and register no tools implicitly.
 * In C the caller keeps the writer alive and reads catalog strings in place. */
static bool agentCycle(int scenario)
{
    bool ok = false;
    xllm_error model;
    xllmErrorInit(&model);
    xllm_session* session = xllmSessionCreate(NULL, &model);
    if (!session) return false;
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_agent* agent = NULL;
    if (scenario == 22) {
        xwork_agent_config config;
        xworkAgentConfigInit(&config);
        config.bRegisterBuiltinTools = false;
        config.pSession = session;
        config.sWorkspaceRoot = ".";
        config.sSystemPrompt = "book";
        agent = xworkAgentCreate(&config, &issue);
    } else {
        xwork_agent_definition_config config;
        xworkAgentDefinitionConfigInit(&config);
        config.bRegisterBuiltinTools = false;
        config.sId = "books";
        config.sSystemPrompt = "book";
        xwork_agent_definition* def = xworkAgentDefinitionCreate(&config, &issue);
        if (!def) goto done;
        xwork_runtime* runtime = xworkRuntimeCreate(NULL, &issue);
        if (runtime) {
            xwork_agent_options options;
            xworkAgentOptionsInit(&options);
            options.pSession = session;
            options.sWorkspaceRoot = ".";
            agent = xworkAgentCreateWithRuntime(runtime, def, &options, &issue);
            xworkRuntimeRelease(runtime);
        }
        xworkAgentDefinitionRelease(def);
    }
    if (!agent) goto done;
    if (scenario == 22 || scenario == 23) {
        ok = xworkAgentToolCount(agent) == 0;
    } else if (scenario == 24) {
        ok = xworkAgentRunBegin(agent, &issue);
        if (ok) xworkAgentRunEnd(agent);
    } else if (scenario == 27) {
        xwork_watchdog_digest digest;
        ok = xworkTaskWatchdog(agent, &digest) && digest.iRunningTasks == 0 && !digest.bShouldWake;
    } else if (xworkAgentRegisterBuiltinReadOnlyTools(agent, &issue)) {
        xwork_tool_info row;
        if (scenario == 25) {
            xwork_tool_catalog* catalog = xworkAgentToolCatalogSnapshot(agent);
            if (catalog) {
                ok = xworkToolCatalogToolAt(catalog, 0, &row) && row.bParallelSafe &&
                     xrtUtf8Count(xrtStrView(row.sName)) == 4;
                xworkToolCatalogRelease(catalog);
            }
        } else {
            xwork_tool_concurrency_config rule;
            xworkToolConcurrencyConfigInit(&rule);
            rule.sToolName = "read";
            rule.sSerialGroup = "books";
            ok = xworkAgentConfigureToolConcurrency(agent, &rule, &issue) &&
                 xworkAgentToolAt(agent, 0, &row) && !row.bParallelSafe &&
                 xrtUtf8Count(xrtStrView(row.sSerialGroup)) == 5;
        }
    }
done:
    if (agent) xworkAgentDestroy(agent);
    xllmSessionDestroy(session);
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
        } else if (scenario < 8) ok = taskCycle(scenario);
        else if (scenario < 14) ok = scheduleCycle(scenario);
        else if (scenario < 16) ok = toolCycle(scenario);
        else if (scenario == 16) ok = scopeCycle();
        else if (scenario == 17) ok = storeCycle();
        else if (scenario < 21) ok = outputCycle(scenario);
        else if (scenario == 21) ok = definitionCycle();
        else ok = agentCycle(scenario);
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xworkSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
