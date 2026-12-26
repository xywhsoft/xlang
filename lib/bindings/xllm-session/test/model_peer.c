#include "xlang_xllm_session.h"
#include <string.h>

/* Drive the 4.0 pending-call ledger directly. The caller runs tools and
 * delivers each result by turn and id, even when completions race. */
static int toolContract(void)
{
    xllm_error issue;
    xllm_session* session = xllmSessionCreate(NULL, &issue);
    if (!session) return 10;
    uint64_t turn = xllmSessionBeginTurn(session);
    xllm_message tools;
    xllmMessageInit(&tools, XLLM_ROLE_ASSISTANT);
    bool ok = turn && xllmSessionAddText(session, turn, XLLM_ROLE_USER, "ask", 0) &&
              xllmMessageAddToolCall(&tools, "a", "count", "{}") &&
              xllmMessageAddToolCall(&tools, "b", "read", "{}") &&
              xllmSessionAddMessage(session, turn, &tools, 0);
    xllmMessageUnit(&tools);
    xllm_pending_tool_call pending = {0};
    ok = ok && xllmSessionPendingToolCallCount(session) == 2 &&
         !xllmSessionAddToolResult(session, turn, "unknown", "wrong", NULL) &&
         xllmSessionAddToolResult(session, turn, "b", "text", NULL) &&
         !xllmSessionAddToolResult(session, turn, "b", "duplicate", NULL) &&
         xllmSessionGetState(session) == XLLM_SESSION_STATE_TOOLS_PARTIAL &&
         xllmSessionPendingToolCallAt(session, 0, &pending) &&
         pending.uTurn == turn && pending.sId && !strcmp(pending.sId, "a") &&
         pending.sName && !strcmp(pending.sName, "count") &&
         xllmSessionAddToolResult(session, turn, "a", "1", NULL) &&
         !xllmSessionPendingToolCallCount(session) && xllmSessionEntryCount(session) == 4;
    xllm_request history;
    xllmRequestInit(&history);
    ok = ok && xllmSessionBuildRequest(session, &history, &issue);
    xllmSessionDestroy(session);
    ok = ok && history.iMessageCount == 4 &&
         history.pMessages[3].eRole == XLLM_ROLE_TOOL && history.pMessages[3].sContent &&
         !strcmp(history.pMessages[3].sContent, "1");
    xllmRequestUnit(&history);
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
    bool ok = defaults && defaults->pPlan && defaults->pSerialize &&
              defaults->pBuildPrompt && defaults->pEvaluate && !defaults->pOnCommitted;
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

static bool offlineTimeout(void* data, const xllm_exchange_request* request,
                           xllm_exchange_response* response, xllm_error* error)
{
    if (!request || !request->sBody || request->uAttempt != 1 ||
        request->iBodySize != strlen(request->sBody) || !strstr(request->sBody, "\"content\":\"test\"") ||
        !response || response->sBody || !error) return false;
    ++*(int*)data;
    error->eCode = XLLM_ERROR_TIMEOUT;
    memcpy(error->sMessage, "offline", sizeof("offline"));
    return false;
}

static int exchangeContract(void)
{
    xllm_error issue;
    int calls = 0;
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = "http://127.0.0.1:1/v1";
    config.sModel = "offline";
    config.uMaxAttempts = 1;
    config.OnExchange = offlineTimeout;
    config.pExchangeData = &calls;
    xllm_client* client = xllmClientCreate(&config, &issue);
    if (!client) return 14;
    xllm_session* source = xllmSessionCreate(NULL, &issue);
    uint64_t turn = source ? xllmSessionBeginTurn(source) : 0;
    xllm_session* target = turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "test", 0) ?
                           xllmSessionFork(source, &issue) : NULL;
    if (source) xllmSessionDestroy(source);
    xllm_response* reply = NULL;
    xllm_request request;
    xllmRequestInit(&request);
    request.bStream = false;
    bool ok = target && xllmSessionBeginModelCall(target, &issue) &&
              xllmSessionBuildRequestView(target, &request, &issue) &&
              xllmClientComplete(client, &request, NULL, &reply, &issue) == XLLM_RESULT_TIMEOUT &&
              calls == 1 && !reply && issue.eCode == XLLM_ERROR_TIMEOUT && !strcmp(issue.sMessage, "offline");
    xllmRequestUnit(&request);
    xllmResponseDestroy(reply);
    xllmClientDestroy(client);
    ok = ok && xllmSessionAbortModelCall(target, &issue) &&
         xllmSessionGetState(target) == XLLM_SESSION_STATE_USER_APPENDED && xllmSessionEntryCount(target) == 1;
    if (target) xllmSessionDestroy(target);
    return ok ? 0 : 15;
}

/* Exercise the packaged C APIs without opening a connection. */
int xl6ModelContract(void)
{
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
    if (!result) result = toolContract();
    if (!result) result = strategyContract();
    if (!result) result = exchangeContract();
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
