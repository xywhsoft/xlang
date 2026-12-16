#include "xlang_xllm_session.h"
#include <string.h>

static bool refuseList(void* user, xllm_request* request)
{
    (void)user;
    (void)request;
    return false;
}

static bool refuseCall(void* user, const xllm_tool_call* call, const xllm_executor_ctx* context,
                       xllm_executor_result* output)
{
    (void)user;
    (void)call;
    (void)context;
    (void)output;
    return false;
}

/* A failed enumeration sets the error and leaves the preceding drain's
 * successful status. Check both against the provider, without the adapter. */
static int rejectedTools(xllm_client* client, xllm_executor* executor)
{
    xllm_error issue;
    xllm_session* writer = xllmSessionCreateBound(NULL, client, &issue);
    if (!writer) return 10;
    xllm_run_policy policy;
    xllmRunPolicyInit(&policy);
    xllm_run_summary summary;
    executor->pListTools = refuseList;
    executor->pExecute = refuseCall;
    xllm_result result = xllmSessionRunWithTools(writer, "refuse", executor, NULL, &policy, &summary, &issue);
    bool ok = result == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_UPSTREAM &&
              !strcmp(issue.sMessage, "executor failed to list tools for the model request") &&
              !summary.uRounds && !summary.uToolCalls && !summary.sFinalText &&
              !summary.bStoppedByPolicy && xllmSessionEntryCount(writer) == 1;
    xllmRunSummaryUnit(&summary);
    xllmSessionDestroy(writer);
    return ok ? 0 : 11;
}

/* A plan that wrote a valid cut before returning false can still be
 * selected. A failed custom evaluator does not set an error on its own. */
static bool declinePlan(xllm_session* session, uint64_t previous, xllm_compaction_plan* plan, void* data)
{
    (void)session;
    (void)previous;
    if (data) plan->uThroughSequence = 2;
    return false;
}

static bool declineEvaluation(xllm_session* session, const char* value, xllm_compaction_quality* report, void* data)
{
    (void)session;
    (void)value;
    (void)data;
    report->bAccepted = true;
    return false;
}

static int strategyContract(void)
{
    xllm_error issue;
    xllm_session* session = xllmSessionCreate(NULL, &issue);
    if (!session) return 12;
    const xllm_compaction_ops* defaults = xllmSessionDefaultCompactionOps();
    bool ok = defaults && defaults->pShouldCompact && defaults->pPlan && defaults->pSerialize &&
              defaults->pBuildPrompt && !defaults->pSummarize && defaults->pEvaluate && !defaults->pOnCommitted;
    for (int i = 0; i < 2 && ok; ++i) {
        uint64_t turn = xllmSessionBeginTurn(session);
        ok = turn && xllmSessionAddText(session, turn, XLLM_ROLE_USER, "request", 0) &&
             xllmSessionAddText(session, turn, XLLM_ROLE_ASSISTANT, "reply", 0);
    }
    xllm_compaction_ops empty = {.pPlan = declinePlan};
    xllm_compaction_ops filled = {.pPlan = declinePlan, .pEvaluate = declineEvaluation, .pUserData = &ok};
    ok = ok && xllmSessionSetCompactionOps(session, &empty);
    xllm_compaction* plan = ok ? xllmSessionPrepareCompaction(session, true, &issue) : NULL;
    ok = ok && !plan && issue.eCode == XLLM_ERROR_PROTOCOL;
    if (plan) xllmCompactionDestroy(plan);
    ok = ok && xllmSessionSetCompactionOps(session, &filled);
    plan = ok ? xllmSessionPrepareCompaction(session, true, &issue) : NULL;
    ok = ok && plan && xllmCompactionThroughSequence(plan) == 2 && issue.eCode == XLLM_ERROR_NONE &&
         xllmCompactionBegin(plan, &issue) && !xllmSessionCommitCompaction(session, plan, "value", &issue) &&
         issue.eCode == XLLM_ERROR_NONE && xllmCompactionAbort(plan, &issue);
    if (plan) xllmCompactionDestroy(plan);
    xllmSessionDestroy(session);
    return ok ? 0 : 13;
}

static xllm_result offlineTimeout(void* data, const xllm_request* request,
                                  const xllm_stream_callbacks* stream, xllm_response** response,
                                  xllm_error* error)
{
    if (stream || !request || request->iMessageCount != 1 || !response || *response || !error)
        return XLLM_RESULT_ERROR;
    ++*(int*)data;
    error->eCode = XLLM_ERROR_TIMEOUT;
    memcpy(error->sMessage, "offline", sizeof("offline"));
    return XLLM_RESULT_TIMEOUT;
}

static int testDriverContract(xllm_client* client)
{
    xllm_error issue;
    xllm_session* empty = xllmSessionCreateForTest(NULL, NULL, NULL, &issue);
    if (empty || issue.eCode != XLLM_ERROR_INVALID_ARGUMENT) {
        xllmSessionDestroy(empty);
        return 14;
    }
    int calls = 0;
    xllm_session* source = xllmSessionCreateForTest(NULL, offlineTimeout, &calls, &issue);
    if (!source) return 15;
    xllm_session* target = xllmSessionCreate(NULL, &issue);
    xllm_response* reply = NULL;
    bool ok = target && xllmSessionBindClient(source, client) && xllmSessionForwardDriver(target, source) &&
              xllmSessionSetTestCall(source, NULL, NULL) && xllmSessionHasDriver(source);
    xllmSessionDestroy(source);
    ok = ok && xllmSessionSend(target, "test", NULL, &reply, &issue) == XLLM_RESULT_TIMEOUT &&
         calls == 1 && !reply && issue.eCode == XLLM_ERROR_TIMEOUT && !strcmp(issue.sMessage, "offline") &&
         xllmSessionEntryCount(target) == 1 && xllmSessionSetTestCall(target, NULL, NULL) &&
         xllmSessionHasDriver(target);
    xllmResponseDestroy(reply);
    xllmSessionDestroy(target);
    return ok ? 0 : 16;
}

/* Exercise the packaged C APIs without opening a connection. */
int xl6ModelContract(void)
{
    xllm_executor executor;
    memset(&executor, 0xff, sizeof(executor));
    xllmExecutorInit(&executor);
    if (executor.uAbiVersion != XLLM_EXECUTOR_ABI_VERSION ||
        executor.uStructSize != sizeof(executor) || executor.pExecuteBatch ||
        executor.pBatchResultsUnit || executor.uReserved[0] || executor.uReserved[1]) return 1;

    xllm_client_config config;
    xllm_error error;
    xllmClientConfigInit(&config);
    config.sBaseUrl = "https://example.invalid/v1";
    config.sModel = "offline";
    xllm_client* client = xllmClientCreate(&config, &error);
    if (!client) return 2;
    xllm_request request;
    xllmRequestInit(&request);
    request.bHasTemperature = true;
    request.fTemperature = 0.125;
    int result = 3;
    if (xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "a\001b")) {
        char* json = xllmClientBuildRequestJson(client, &request, &error);
        result = json && strstr(json, "a\\u0001b") && strstr(json, "\"temperature\":0.125") ? 0 : 4;
        if (json) xllmFree(json);
    }
    xllmRequestUnit(&request);
    if (!result) result = rejectedTools(client, &executor);
    if (!result) result = strategyContract();
    if (!result) result = testDriverContract(client);
    xllmClientDestroy(client);
    if (result) return result;

    xllm_session_config options;
    xllmSessionConfigInit(&options);
    xllm_session* session = xllmSessionCreate(&options, &error);
    if (!session) return 5;
    result = 6;
    if (!xllmSessionBeginModelCall(session, &error) &&
        strstr(error.sMessage, "begin model call requires state user_appended (current: idle)")) {
        uint64_t turn = xllmSessionBeginTurn(session);
        if (turn && xllmSessionAddText(session, turn, XLLM_ROLE_USER, "hello", 0) &&
            xllmSessionEntryCount(session) == 1 && xllmSessionBeginModelCall(session, &error) &&
            xllmSessionGetState(session) == XLLM_SESSION_STATE_MODEL_IN_FLIGHT &&
            xllmSessionAbortModelCall(session, &error) &&
            xllmSessionGetState(session) == XLLM_SESSION_STATE_USER_APPENDED &&
            xllmSessionClear(session, &error) && !xllmSessionEntryCount(session)) result = 0;
        else result = 7;
    }
    xllmSessionDestroy(session);
    return result;
}
