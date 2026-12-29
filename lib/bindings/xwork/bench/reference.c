#include "reference.h"
#include <string.h>

void xworkSampleHeap(XworkSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XworkSample){0, stats.AllocCount, stats.ReallocCount};
}

bool xworkCheckSnapshots(const xwork_task_snapshot* tasks, const xwork_event_snapshot* events, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        xwork_task_info row, found;
        xwork_event event;
        if (!xworkTaskSnapshotTaskAt(tasks, 0, &row) ||
            !xworkTaskSnapshotFind(tasks, row.uTaskId, &found) ||
            !xworkEventSnapshotAt(events, 0, &event) ||
            found.uTaskId != event.uTaskId || found.uRevision != event.uTaskRevision ||
            found.eState != XWORK_TASK_PENDING || found.eState != event.eTaskState)
            return false;
    }
    return true;
}

static bool noHeader(void* user, const char* server, const char* endpoint, bool refresh, xcancel* cancel,
                     uint64_t deadline, char* header, size_t capacity, xwork_error* issue)
{
    (void)user; (void)server; (void)endpoint; (void)refresh; (void)cancel; (void)deadline; (void)issue;
    if (!capacity) return false;
    header[0] = 0;
    return true;
}

static bool holdProcess(void* user, void** lease) { *lease = user; return true; }
static void dropProcess(void* user, void* lease) { (void)user; (void)lease; }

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
    if (scenario == 43) {
        ok = xworkRuntimeSetMcpAuthorizationProvider(runtime, noHeader, NULL) &&
             xworkRuntimeSetMcpAuthorizationProvider(runtime, NULL, NULL);
        goto done;
    }
    if (scenario == 35) {
        xwork_mcp_server_config config;
        xwork_mcp_server_info info;
        xworkMcpServerConfigInit(&config);
        config.sServerId = "books";
        config.sSummary = "local";
        config.sProgram = "books-provider";
        config.bEnabled = false;
        xworkMcpServerInfoInit(&info);
        ok = xworkRuntimeRegisterMcpServer(runtime, &config, &issue) &&
             xworkRuntimeMcpServerGetInfo(runtime, "books", &info) &&
             !info.bConnected && !info.bEnabled &&
             xworkRuntimeUnregisterMcpServer(runtime, "books", &issue);
        goto done;
    }
    if (scenario == 36) {
        xwork_mcp_stdio_config config;
        xwork_mcp_info info;
        xworkMcpStdioConfigInit(&config);
        config.sServerName = "books";
        config.sProgram = "books-provider";
        xwork_mcp_client* client = xworkMcpClientCreate(&config, &issue);
        ok = client && xworkMcpClientGetInfo(client, &info) && !info.bConnected && !info.iToolCount;
        if (client) xworkMcpClientDestroy(client);
        goto done;
    }
    if (scenario == 34) {
        xwork_artifact_info info;
        xwork_artifact_chunk chunk;
        xworkArtifactInfoInit(&info);
        xworkArtifactChunkInit(&chunk);
        ok = !xworkRuntimeArtifactAt(runtime, 0, &info) &&
             !xworkRuntimeArtifactGetInfo(runtime, 1, &info) &&
             !xworkRuntimeReadArtifact(runtime, 1, 0, 0, &chunk, &issue) && chunk.iSize == 0;
        xworkArtifactChunkUnit(&chunk);
        goto done;
    }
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

/* Both callbacks use the same test-response allocator in the XLLM provider. */
/* Use the same provider-owned reply allocation as ExchangeResponse.reply.
 * The response is freed by XLLM, including in the dynamic build. */
static bool modelReply(void* user, const xllm_exchange_request* request,
                       xllm_exchange_response* response, xllm_error* failure)
{
    (void)user;
    (void)request;
    (void)failure;
    return xl6XllmExchangeReply(response, 200, XRT_STR_LITERAL("{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"done\"},\"finish_reason\":\"stop\"}],\"usage\":{\"prompt_tokens\":3,\"completion_tokens\":2,\"total_tokens\":5}}"), XRT_STR_LITERAL(""));
}

static xllm_client* localClient(xllm_error* model)
{
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = "http://127.0.0.1:1/v1";
    config.sModel = "local";
    config.OnExchange = modelReply;
    return xllmClientCreate(&config, model);
}

static bool checkRoute(void* data, const xwork_model_attempt* attempt,
                       xwork_model_route* route, xllm_error* issue)
{
    (void)data;
    (void)issue;
    if (attempt->ePurpose != XWORK_MODEL_AGENT) return false;
    route->uOutputLimit = 128;
    return true;
}

/* Both paths begin with a new empty session and register no tools implicitly.
 * In C the caller keeps the writer alive and reads catalog strings in place. */
static xwork_result bookCount(void* data, const xwork_tool_context* context, const char* arguments,
                              xwork_tool_result_writer* writer, xwork_error* issue)
{
    (void)data; (void)context; (void)arguments; (void)issue;
    return xworkToolResultWriterWriteText(writer, "3") && xworkToolResultWriterSetSuccess(writer, true)
        ? XWORK_RESULT_OK : XWORK_RESULT_ERROR;
}

static bool checkEvent(void* user, const xwork_event* event)
{
    (void)user;
    return event->uSchemaVersion == XWORK_EVENT_SCHEMA_VERSION;
}

static xwork_result checkPhase(void* data, xwork_agent_extension_context* context, xwork_error* issue)
{
    (void)data;
    (void)issue;
    if (context->ePhase == XWORK_AGENT_EXTENSION_RUN_PREPARE && context->bResume)
        return XWORK_RESULT_ERROR;
    if (context->ePhase == XWORK_AGENT_EXTENSION_RUN_FINISHED && context->eRunResult != XWORK_RESULT_OK)
        return XWORK_RESULT_ERROR;
    return XWORK_RESULT_OK;
}

static bool observerCycle(int scenario)
{
    xllm_error model;
    xllmErrorInit(&model);
    xllm_session* session = xllmSessionCreate(NULL, &model);
    if (!session) return false;
    xllm_client* client = localClient(&model);
    bool ok = client != NULL;
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_agent_config config;
    xworkAgentConfigInit(&config);
    config.bRegisterBuiltinTools = false;
    config.pSession = session;
    config.sWorkspaceRoot = ".";
    config.sSystemPrompt = "book";
    if (scenario == 47 || scenario == 48) config.OnEvent = checkEvent;
    config.pClient = client;
    if (scenario >= 49) config.OnAcquireModel = checkRoute;
    if (scenario == 50) config.OnExtension = checkPhase;
    xwork_agent* agent = ok ? xworkAgentCreate(&config, &issue) : NULL;
    xwork_run_result result = {0};
    ok = agent && xworkAgentRun(agent, "prompt", &result, &issue) == XWORK_RESULT_OK &&
         result.uModelCalls == 1 && result.tLastUsage.uTotalTokens == 5;
    xworkRunResultUnit(&result);
    if (agent) xworkAgentDestroy(agent);
    if (client) xllmClientDestroy(client);
    xllmSessionDestroy(session);
    return ok;
}

static bool recordOwner(void* data, const xwork_event* event)
{
    xwork_scheduled_task_config* task = data;
    if (event->eKind == XWORK_EVENT_AGENT_START) task->uOwnerAgentId = event->uAgentId;
    return true;
}

static bool agentCycle(int scenario)
{
    bool ok = false;
    xllm_error model;
    xllmErrorInit(&model);
    xllm_session* session = xllmSessionCreate(NULL, &model);
    if (!session) return false;
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_scheduled_task_config task;
    xllm_client* client = NULL;
    xwork_agent* agent = NULL;
    if ((scenario == 31 || scenario == 32 || scenario == 33) && !(client = localClient(&model))) goto done;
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
            options.pClient = client;
            options.sWorkspaceRoot = ".";
            if (scenario == 33) {
                xworkScheduledTaskConfigInit(&task);
                options.OnEvent = recordOwner;
                options.pEventUserData = &task;
            }
            agent = xworkAgentCreateWithRuntime(runtime, def, &options, &issue);
            if (agent && scenario == 33) {
                xwork_run_result result = {0};
                xwork_result status = xworkAgentRun(agent, "prompt", &result, &issue);
                xworkRunResultUnit(&result);
                task.sLabel = "book";
                uint64_t id;
                xwork_task_notice row;
                ok = status == XWORK_RESULT_OK && task.uOwnerAgentId && !xworkAgentToolCount(agent) &&
                     xworkRuntimeCreateScheduledTask(runtime, &task, &id, &issue) &&
                     xworkRuntimeStartScheduledTask(runtime, id, &issue) &&
                     xworkRuntimeFinishScheduledTask(runtime, id, XWORK_RESULT_OK, "done", &issue) &&
                     xworkAgentTakeTaskNotices(agent, &row, 1) == 1 && row.uTaskId == id &&
                     row.sPreview && strcmp(row.sPreview, "done") == 0;
            }
            xworkRuntimeRelease(runtime);
        }
        xworkAgentDefinitionRelease(def);
    }
    if (!agent || scenario == 33) goto done;
    if (scenario == 22 || scenario == 23) {
        ok = xworkAgentToolCount(agent) == 0;
    } else if (scenario == 24) {
        ok = xworkAgentRunBegin(agent, &issue);
        if (ok) xworkAgentRunEnd(agent);
    } else if (scenario == 27) {
        xwork_watchdog_digest digest;
        ok = xworkTaskWatchdog(agent, &digest) && digest.iRunningTasks == 0 && !digest.bShouldWake;
    } else if (scenario == 42) {
        ok = xworkAgentSetProcessOwner(agent, holdProcess, dropProcess, agent, &issue) &&
             xworkAgentSetProcessOwner(agent, NULL, NULL, NULL, &issue);
    } else if (scenario == 40 || scenario == 41) {
        xwork_tool_definition books = {0};
        books.sName = "count_books";
        books.sDescription = "count";
        books.sParametersJson = "{}";
        books.uEffects = XWORK_TOOL_EFFECT_READ_ONLY;
        books.OnExecuteV2 = bookCount;
        if (scenario == 40) {
            ok = xworkAgentRegisterTool(agent, &books, &issue) &&
                 xworkAgentUnregisterTool(agent, "count_books", &issue);
        } else {
            size_t removed = 0;
            ok = xworkAgentReplaceToolsBySource(agent, "books", &books, 1, &removed, &issue) &&
                 removed == 0 && xworkAgentUnregisterToolsBySource(agent, "books", &removed, &issue) && removed == 1;
        }
    } else if (scenario == 39) {
        xwork_executor executor;
        ok = xworkExecutorBind(&executor, agent, &issue);
        if (ok) xworkExecutorUnbind(&executor);
    } else if (scenario == 37 || scenario == 38) {
        xwork_run_config config;
        xwork_run_info info;
        xworkRunConfigInit(&config);
        xworkRunInfoInit(&info);
        config.sPrompt = "prompt";
        xwork_run* run = xworkRunCreate(agent, &config, &issue);
        ok = run && xworkRunGetInfo(run, &info) && info.eState == XWORK_RUN_CREATED;
        if (ok && scenario == 38) {
            xwork_run_result result = {0};
            ok = xworkRunStart(run, &issue) &&
                 xworkRunWait(run, config.uDeadline, &result, &issue) == XWORK_RESULT_ERROR &&
                 xworkRunGetInfo(run, &info) && info.eState == XWORK_RUN_FAILED;
            xworkRunResultUnit(&result);
        }
        if (run) xworkRunDestroy(run);
    } else if (scenario == 31 || scenario == 32) {
        xwork_run_result result = {0};
        xwork_result status = XWORK_RESULT_ERROR;
        if (scenario == 31) {
            status = xworkAgentRun(agent, "prompt", &result, &issue);
        } else {
            uint64_t turn = xllmSessionBeginTurn(session);
            xwork_resume_options options;
            xworkResumeOptionsInit(&options);
            if (xllmSessionAddText(session, turn, XLLM_ROLE_USER, "prompt", 0))
                status = xworkAgentResumeWithOptions(agent, &options, &result, &issue);
        }
        ok = status == XWORK_RESULT_OK && result.uModelCalls == 1 && result.tLastUsage.uTotalTokens == 5 &&
             result.sFinalText && strcmp(result.sFinalText, "done") == 0;
        xworkRunResultUnit(&result);
    } else if (scenario == 30) {
        uint64_t turn = xllmSessionBeginTurn(session);
        xllm_message msg;
        xllmMessageInit(&msg, XLLM_ROLE_ASSISTANT);
        if (xllmMessageAddToolCall(&msg, "id", "missing", "{}") &&
            xllmSessionAddMessage(session, turn, &msg, 0)) {
            xwork_recovery_snapshot* snap = xworkAgentRecoverySnapshot(agent, &issue);
            xwork_recovery_call_info row;
            xworkRecoveryCallInfoInit(&row);
            ok = snap && xworkRecoverySnapshotCount(snap) == 1 &&
                 xworkRecoverySnapshotAt(snap, 0, &row) && row.uTurn == turn && !row.bToolAvailable;
            xworkRecoverySnapshotRelease(snap);
        }
        xllmMessageUnit(&msg);
    } else if (scenario == 29) {
        xwork_subagent_definition_config sub;
        xworkSubagentDefinitionConfigInit(&sub);
        sub.sName = "book";
        sub.sDescription = "books";
        sub.sSystemPrompt = "lookup";
        if (xworkAgentReplaceSubagentDefinitions(agent, &sub, 1, &issue)) {
            xwork_subagent_catalog* roster = xworkAgentSubagentCatalogSnapshot(agent);
            xwork_subagent_definition_info row;
            xworkSubagentDefinitionInfoInit(&row);
            ok = roster && xworkSubagentCatalogDefinitionAt(roster, 0, &row) &&
                 row.bReadOnly && row.uMaxTurns == 8;
            xworkSubagentCatalogRelease(roster);
        }
    } else if (scenario == 28 && xworkAgentRegisterBuiltinReadOnlyTools(agent, &issue)) {
        xllm_message calls;
        xllmMessageInit(&calls, XLLM_ROLE_ASSISTANT);
        if (xllmMessageAddToolCall(&calls, "one", "read", "{\"path\":\".\"}") &&
            xllmMessageAddToolCall(&calls, "two", "read", "{\"path\":\".\"}")) {
            xwork_tool_batch_plan* plan = xworkAgentPlanToolBatch(agent, calls.pToolCalls,
                                                                 calls.iToolCallCount, NULL, &issue);
            if (plan) {
                xwork_tool_batch_item_info item;
                xworkToolBatchItemInfoInit(&item);
                ok = xworkToolBatchPlanCount(plan) == 2 && xworkToolBatchPlanWaveCount(plan) == 1 &&
                     xworkToolBatchPlanItemAt(plan, 1, &item) && item.iSequence == 1 && item.uWave == 0 &&
                     item.iResourceCount == 1 && item.pResources[0].uAccess == XWORK_RESOURCE_ACCESS_READ;
                xworkToolBatchPlanRelease(plan);
            }
        }
        xllmMessageUnit(&calls);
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
    if (client) xllmClientDestroy(client);
    xllmSessionDestroy(session);
    return ok;
}

/* Same publication, snapshot and release order as the two catalog workloads. */
static bool measureSubagents(size_t count, bool reuse, XworkSample* sample)
{
    xllm_error model;
    xllmErrorInit(&model);
    xllm_session* session = xllmSessionCreate(NULL, &model);
    if (!session) return false;
    xwork_error issue;
    xworkErrorInit(&issue);
    xwork_agent_config config;
    xworkAgentConfigInit(&config);
    config.bRegisterBuiltinTools = false;
    config.pSession = session;
    config.sWorkspaceRoot = ".";
    config.sSystemPrompt = "book";
    xwork_agent* agent = xworkAgentCreate(&config, &issue);
    bool ok = agent != NULL;
    xwork_subagent_catalog* held = NULL;
    XworkSample before;
    xworkSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xwork_subagent_definition_config sub;
        xworkSubagentDefinitionConfigInit(&sub);
        sub.sName = "book";
        sub.sDescription = "books";
        sub.sSystemPrompt = "lookup";
        if (!xworkAgentReplaceSubagentDefinitions(agent, &sub, 1, &issue)) {
            ok = false;
            break;
        }
        xwork_subagent_catalog* catalog = xworkAgentSubagentCatalogSnapshot(agent);
        xwork_subagent_definition_info row;
        xworkSubagentDefinitionInfoInit(&row);
        ok = catalog && xworkSubagentCatalogDefinitionAt(catalog, 0, &row) &&
             row.bReadOnly && row.uMaxTurns == 8;
        if (reuse && ok) {
            xworkSubagentCatalogRelease(held);
            held = catalog;
        } else {
            xworkSubagentCatalogRelease(catalog);
        }
    }
    double elapsed = xrtTimer() - start;
    xworkSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xworkSubagentCatalogRelease(held);
    if (agent) xworkAgentDestroy(agent);
    xllmSessionDestroy(session);
    return ok;
}

/* Compare identical in-memory documents, checks and three-byte resources.
 * Registration and the initial selection are outside each repeated operation. */
static bool allowSkill(void* data, const xwork_skill_selection* item,
                       xwork_skill_requirement requirement, const char* name)
{
    (void)data;
    (void)item;
    (void)name;
    return requirement == XWORK_SKILL_ACCESS || requirement == XWORK_SKILL_READ_RESOURCE;
}

static bool readSkill(void* data, const xwork_skill_selection* item, const char* path,
                      size_t limit, void** buffer, size_t* bytes)
{
    (void)data;
    (void)item;
    (void)path;
    if (limit < 3 || !(*buffer = xrtMalloc(3))) return false;
    memcpy(*buffer, "a\0b", 3);
    *bytes = 3;
    return true;
}

static int measureSkill(size_t count, int scenario, XworkSample* sample)
{
    const char header[] = "---\nname: verify\ndescription: Local\narguments: [target]\nassets: [assets/a.bin]\n---\n";
    const char text[] = "---\nname: verify\ndescription: Local\narguments: [target]\nassets: [assets/a.bin]\n---\nInspect $target";
    const char* names[] = {"target"};
    xwork_error issue;
    xworkErrorInit(&issue);
    const xwork_skill_source source = {"verify", "tutorial", "demo", text, sizeof(text) - 1, 0};
    const xwork_skill_access access = {.OnAllow = allowSkill, .OnRead = readSkill};
    xwork_skill_catalog* catalog = xworkSkillCatalogCreate(&source, 1, &issue);
    if (!catalog) return 0;
    xwork_skill_selection first;
    size_t cursor = 0;
    bool ok = xworkSkillSearch(catalog, &access, "verify", &cursor, &first, 1) == 1;
    const xwork_skill_strings parameters = first.Info.Arguments;
    xwork_skill_selection reusable;
    XworkSample before;
    xworkSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 54) {
            ok = xworkSkillHeaderBytes(text, sizeof(text) - 1, true) == sizeof(header) - 1 &&
                 xworkSkillResourcePathValid("assets/a.bin");
        } else if (scenario == 55) {
            xwork_skill_document* doc = xworkSkillParse(text, sizeof(text) - 1, &issue);
            xwork_skill_info info;
            ok = doc && xworkSkillInfo(doc, &info) && info.Arguments.Count == 1 && info.BodyBytes == 15;
            xworkSkillDestroy(doc);
        } else if (scenario == 56 || scenario == 59) {
            char* result = scenario == 56
                ? xworkSkillExpand("Inspect $target", "demo", "alpha", names, 1, &issue)
                : xworkSkillInvoke(catalog, &access, "verify", first.Info.Digest, "alpha", &issue);
            ok = result && strlen(result) == 13;
            xrtFree(result);
        } else if (scenario == 57) {
            xwork_skill_catalog* next = xworkSkillCatalogCreate(&source, 1, &issue);
            ok = next != NULL;
            xworkSkillCatalogDestroy(next);
        } else if (scenario == 58) {
            xwork_skill_selection row;
            cursor = 0;
            ok = xworkSkillSearch(catalog, &access, "verify", &cursor, &row, 1) == 1 &&
                 cursor == 1 && row.Info.Arguments.Count == 1;
        } else if (scenario == 61) {
            cursor = 0;
            ok = xworkSkillSearch(catalog, &access, "verify", &cursor, &reusable, 1) == 1 &&
                 cursor == 1 && reusable.Info.Arguments.Count == 1;
        } else if (scenario == 62) {
            char* result = xworkSkillExpand("Inspect $target", "demo", "alpha",
                                            parameters.Items, parameters.Count, &issue);
            ok = result && strlen(result) == 13;
            xrtFree(result);
        } else if (scenario == 60) {
            void* buffer = NULL;
            size_t bytes = 0;
            ok = xworkSkillRead(catalog, &access, "verify", first.Info.Digest, "assets/a.bin",
                                3, &buffer, &bytes, &issue) && bytes == 3;
            xrtFree(buffer);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xworkSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xworkSkillCatalogDestroy(catalog);
    return ok;
}

int xworkReference(size_t count, int scenario, XworkSample* sample)
{
    if (scenario == 63) return measureSubagents(count, true, sample);
    if (scenario >= 54) return measureSkill(count, scenario, sample);
    if (scenario == 44 || scenario == 45 || scenario == 51) return measureSubagents(count, false, sample);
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
        } else if (scenario < 8 || (scenario >= 34 && scenario <= 36) || scenario == 43) ok = taskCycle(scenario);
        else if (scenario < 14) ok = scheduleCycle(scenario);
        else if (scenario < 16) ok = toolCycle(scenario);
        else if (scenario == 16) ok = scopeCycle();
        else if (scenario == 17) ok = storeCycle();
        else if (scenario < 21) ok = outputCycle(scenario);
        else if (scenario == 21) ok = definitionCycle();
        else if (scenario >= 46 && scenario <= 50) ok = observerCycle(scenario);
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
