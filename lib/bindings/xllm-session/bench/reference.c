#include "reference.h"
#include <string.h>

void xllm_sessionSampleHeap(XllmSessionSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSessionSample){0, stats.AllocCount, stats.ReallocCount};
}

/* Compare with a caller that also needs an independent snapshot.
 * Both source strings in this workload are non-NULL. */
static bool ownConfig(const xllm_session* session, xllm_session_config* out)
{
    xllm_session_config record;
    if (!xllmSessionGetConfig(session, &record)) return false;
    size_t a = strlen(record.sSummaryStyle) + 1;
    size_t b = strlen(record.sSnapshotPath) + 1;
    char* style = xrtMalloc(a);
    if (!style) return false;
    char* path = xrtMalloc(b);
    if (!path) {
        xrtFree(style);
        return false;
    }
    memcpy(style, record.sSummaryStyle, a);
    memcpy(path, record.sSnapshotPath, b);
    if (out->sSummaryStyle) xrtFree((void*)out->sSummaryStyle);
    if (out->sSnapshotPath) xrtFree((void*)out->sSnapshotPath);
    record.sSummaryStyle = style;
    record.sSnapshotPath = path;
    *out = record;
    return true;
}

static int sessionReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_session_config config, out, bad;
    xllm_session_stats stats;
    xllm_session_budget budget;
    xllm_message message;
    xllm_error issue;
    const xllm_model_profile* profile = xllmModelProfileBuiltin("glm-5.2");
    xllmSessionConfigInit(&config);
    config.sSummaryStyle = "general";
    config.sSnapshotPath = "local.json";
    xllmSessionConfigInit(&out);
    xllmSessionConfigInit(&bad);
    bad.uContextWindowTokens = 0;
    xllmSessionBudgetInit(&budget);
    xllm_session* session = xllmSessionCreate(NULL, &issue);
    xllm_session* named = xllmSessionCreate(&config, &issue);
    xllmMessageInit(&message, XLLM_ROLE_USER);
    bool ok = session && named && profile && xllmMessageSetContent(&message, "hello") &&
              xllmSessionGetBudget(session, &budget);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 3) {
            xllm_session_config local;
            xllmSessionConfigInit(&local);
            ok = local.uMaxOutputTokens == 131072;
        } else if (scenario == 4) {
            xllm_session_budget local;
            xllmSessionBudgetInit(&local);
            ok = local.uAbiVersion == 1;
        } else if (scenario == 5) {
            xllm_session_stats local = {0};
            ok = local.uEntryCount == 0;
        } else if (scenario == 6) {
            xllm_session* next = xllmSessionCreate(NULL, &issue);
            ok = next != NULL;
            xllmSessionDestroy(next);
        } else if (scenario == 7) {
            xllm_session* next = xllmSessionCreate(&config, &issue);
            ok = next != NULL;
            xllmSessionDestroy(next);
        } else if (scenario == 8) {
            ok = xllmSessionCreate(&bad, &issue) == NULL && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        } else if (scenario == 9) {
            ok = xllmSessionGetConfig(session, &out);
        } else if (scenario == 10) {
            ok = xllmSessionGetConfig(named, &out);
        } else if (scenario == 11) {
            out.sSummaryStyle = "general";
        } else if (scenario == 12) {
            ok = xrtUtf8Count(xrtStrView(config.sSummaryStyle)) == 7;
        } else if (scenario == 13) {
            ok = xllmSessionGetBudget(session, &budget);
        } else if (scenario == 14) {
            ok = budget.uInputBudgetTokens == 164032;
        } else if (scenario == 15) {
            ok = xllmSessionGetStats(session, &stats);
        } else if (scenario == 16) {
            ok = xllmSessionGetState(session) == XLLM_SESSION_STATE_IDLE &&
                 !xllmSessionHasDriver(session) && xllmSessionCurrentTurn(session) == 0 &&
                 xllmSessionLastSequence(session) == 0 && xllmSessionEntryCount(session) == 0;
        } else if (scenario == 17) {
            ok = xllmSessionConfigInitFromProfile(&out, profile, &issue);
        } else if (scenario == 18) {
            xllm_session* next = xllmSessionCreateForProfile(NULL, profile, &issue);
            ok = next != NULL;
            xllmSessionDestroy(next);
        } else if (scenario == 19) {
            ok = xllmSessionApplyProfile(session, NULL, profile, &issue);
        } else if (scenario == 20) {
            ok = xllmSessionBeginTurn(session) != 0 && xllmSessionClear(session, &issue);
        } else if (scenario == 21) {
            uint64_t turn = xllmSessionBeginTurn(session);
            ok = turn && xllmSessionAddText(session, turn, XLLM_ROLE_USER, "hello", 0) &&
                 xllmSessionClear(session, &issue);
        } else if (scenario == 22) {
            uint64_t turn = xllmSessionBeginTurn(session);
            ok = turn && xllmSessionAddMessage(session, turn, &message, 0) &&
                 xllmSessionClear(session, &issue);
        } else if (scenario == 23) {
            ok = xllmSessionBeginTurn(session) && xllmSessionBeginModelCall(session, &issue) &&
                 xllmSessionAbortModelCall(session, &issue) && xllmSessionClear(session, &issue);
        } else if (scenario == 24) {
            ok = ownConfig(named, &out);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 24) {
        if (out.sSummaryStyle) xrtFree((void*)out.sSummaryStyle);
        if (out.sSnapshotPath) xrtFree((void*)out.sSnapshotPath);
    }
    xllmMessageUnit(&message);
    xllmSessionDestroy(named);
    xllmSessionDestroy(session);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xllm_sessionReference(size_t count, int scenario, XllmSessionSample* sample)
{
    if (scenario >= 3) return sessionReference(count, scenario, sample);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xrtUtf8Count(xrtStrView(xllmSessionStateName(XLLM_SESSION_STATE_MODEL_IN_FLIGHT))) == 15;
        else if (scenario == 1) ok = xllmSessionComputeSafetyReserve(300000) == 9000;
        else if (scenario == 2) ok = xllmSessionComputeOutputReserve(120000, 8192) == 8192;
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
