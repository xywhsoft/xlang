#include "reference.h"
#include "xlang_xllm_session_data.h"
#include <string.h>

void xllm_sessionSampleHeap(XllmSessionSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSessionSample){0, stats.AllocCount, stats.ReallocCount};
}

/* Compare with a caller that also needs an independent snapshot.
 * Both source strings in this workload are non-NULL. */
static inline bool copyConfigText(xllm_session_config record, xllm_session_config* out)
{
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

static bool ownConfig(const xllm_session* session, xllm_session_config* out)
{
    xllm_session_config record;
    return xllmSessionGetConfig(session, &record) && copyConfigText(record, out);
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

static int ledgerReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session* source = xllmSessionCreate(NULL, &issue);
    xllm_message tool;
    xllmMessageInit(&tool, XLLM_ROLE_ASSISTANT);
    xllm_usage usage = {.uInputTokens = 120, .uOutputTokens = 8, .uTotalTokens = 128};
    const unsigned char image[] = {'a', 0, 'b'};
    bool ok = source && xllmMessageAddToolCall(&tool, "id", "sum", "{}") &&
              xllmSessionSetSystemPrompt(source, "short", &issue);
    uint64_t turn = xllmSessionBeginTurn(source);
    ok = ok && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "hello", 0) &&
         xllmSessionNoteFileRead(source, "in.txt") && xllmSessionNoteFileModified(source, "out.txt") &&
         xllmSessionAddMessage(source, turn, &tool, 0);
    if (scenario == 41) ok = ok && xllmSessionTruncateAfter(source, 2, &issue);
    if (scenario >= 43) ok = ok && xllmSessionClear(source, &issue);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 25) {
            xllm_session_entry_view entry = {.iSize = sizeof(entry)};
            ok = xllmSessionEntryAt(source, 1, &entry) && entry.uSequence == 2;
        } else if (scenario == 26) {
            xllm_session_entry_view entry = {.iSize = sizeof(entry)};
            ok = xllmSessionEntryAt(source, 1, &entry) &&
                 xrtUtf8Count(xrtStrView(entry.pMessage->sContent)) == 5;
        } else if (scenario == 27) {
            xllm_session_entry_view entry = {.iSize = sizeof(entry)};
            ok = !xllmSessionEntryAt(source, 10, &entry);
        } else if (scenario == 28) {
            xllm_session_entry_view entry = {.iSize = sizeof(entry)};
            ok = xllmSessionEntryAt(source, 2, &entry) && entry.pMessage->iToolCallCount &&
                 xrtUtf8Count(xrtStrView(entry.pMessage->pToolCalls[0].sArgumentsJson)) == 2;
        } else if (scenario == 29) {
            ok = xrtUtf8Count(xrtStrView(xllmSessionGetSystemPrompt(source))) == 5;
        } else if (scenario == 30) {
            ok = xllmSessionSetSystemPrompt(source, "short", &issue);
        } else if (scenario == 31) {
            xllm_file_ledger ledger;
            ok = xllmSessionGetFileLedger(source, &ledger) && ledger.iReadFileCount &&
                 xrtUtf8Count(xrtStrView(ledger.psReadFiles[0])) == 6;
        } else if (scenario == 32) {
            ok = xllmSessionNoteFileRead(source, "in.txt") && xllmSessionNoteFileModified(source, "out.txt");
        } else if (scenario == 33) {
            xllm_session_tail tail;
            ok = xllmSessionGetTail(source, &tail) && tail.bHasMessage && tail.eRole == XLLM_ROLE_ASSISTANT;
        } else if (scenario == 34) {
            xllm_session_summary summary;
            ok = xllmSessionGetSummary(source, &summary) && !summary.sText;
        } else if (scenario == 35) {
            ok = xllmSessionPendingToolCallCount(source) == 1;
        } else if (scenario == 36) {
            xllm_pending_tool_call pending;
            ok = xllmSessionPendingToolCallAt(source, 0, &pending) &&
                 xrtUtf8Count(xrtStrView(pending.sName)) == 3;
        } else if (scenario == 37) {
            ok = xllmSessionRecordUsage(source, &usage);
        } else if (scenario == 38) {
            xllm_session* child = xllmSessionFork(source, &issue);
            ok = child != NULL;
            xllmSessionDestroy(child);
        } else if (scenario == 39) {
            xllm_session* child = xllmSessionForkAt(source, 2, &issue);
            ok = child != NULL;
            xllmSessionDestroy(child);
        } else if (scenario == 40) {
            ok = !xllmSessionForkAt(source, 9, &issue) && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        } else if (scenario == 41) {
            ok = xllmSessionAddMessage(source, turn, &tool, 0) && xllmSessionTruncateAfter(source, 2, &issue);
        } else if (scenario == 42) {
            xllm_request request;
            xllmRequestInit(&request);
            ok = xllmSessionBuildRequest(source, &request, &issue) && request.iMessageCount == 3;
            xllmRequestUnit(&request);
        } else if (scenario == 43) {
            uint64_t n = xllmSessionBeginTurn(source);
            ok = n && xllmSessionAddReference(source, n, "in.txt", "hello") && xllmSessionClear(source, &issue);
        } else if (scenario == 44) {
            uint64_t n = xllmSessionBeginTurn(source);
            ok = n && xllmSessionAddMessage(source, n, &tool, 0) &&
                 xllmSessionAddToolResult(source, n, "id", "hello") && xllmSessionClear(source, &issue);
        } else if (scenario == 45) {
            uint64_t n = xllmSessionBeginTurn(source);
            ok = n && xllmSessionAddMessage(source, n, &tool, 0) &&
                 xllmSessionAddToolResultWithImage(source, n, "id", "hello", image, sizeof(image), "image/png") &&
                 xllmSessionClear(source, &issue);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xllmMessageUnit(&tool);
    xllmSessionDestroy(source);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static int snapshotReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session_config config, out;
    xllm_session_budget budget;
    xllm_session_stats stats;
    xllmSessionConfigInit(&config);
    config.sSummaryStyle = "general";
    config.sSnapshotPath = "local.json";
    xllmSessionConfigInit(&out);
    xllmSessionBudgetInit(&budget);
    xllm_session* source = xllmSessionCreate(&config, &issue);
    xllm_message tool;
    xllmMessageInit(&tool, XLLM_ROLE_ASSISTANT);
    xllm_request target;
    xllmRequestInit(&target);
    bool ok = source && xllmMessageAddToolCall(&tool, "id", "sum", "{}") &&
              xllmSessionSetSystemPrompt(source, "short", &issue);
    uint64_t turn = xllmSessionBeginTurn(source);
    ok = ok && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "hello", 0) &&
         xllmSessionNoteFileRead(source, "in.txt") && xllmSessionNoteFileModified(source, "out.txt") &&
         xllmSessionAddMessage(source, turn, &tool, 0) && xllmRequestAddTextMessage(&target, XLLM_ROLE_USER, "before");
    if (scenario == 61) {
        xllm_usage usage = {.uInputTokens = 400000, .uTotalTokens = 400000};
        ok = ok && xllmSessionRecordUsage(source, &usage);
    }
    xllm_session_snapshot* snap = ok ? xllmSessionSnapshotCreate(source, &issue) : NULL;
    ok = ok && snap;
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 47) {
            xllm_session_snapshot* child = xllmSessionSnapshotCreate(source, &issue);
            ok = child != NULL;
            xllmSessionSnapshotRelease(child);
        } else if (scenario == 48) {
            xllm_session_snapshot* child = xllmSessionSnapshotRetain(snap);
            ok = child != NULL;
            xllmSessionSnapshotRelease(child);
        } else if (scenario == 49) {
            ok = xllmSessionSnapshotGetState(snap) == XLLM_SESSION_STATE_TOOLS_PENDING &&
                 xllmSessionSnapshotCurrentTurn(snap) == 1;
        } else if (scenario == 50) {
            ok = xllmSessionSnapshotGetBudget(snap, &budget);
        } else if (scenario == 51) {
            ok = xllmSessionSnapshotGetStats(snap, &stats);
        } else if (scenario == 52) {
            ok = xllmSessionSnapshotGetConfig(snap, &out);
        } else if (scenario == 53) {
            xllm_session_config record;
            ok = xllmSessionSnapshotGetConfig(snap, &record) && copyConfigText(record, &out);
        } else if (scenario == 54) {
            xllm_session_tail tail;
            ok = xllmSessionSnapshotGetTail(snap, &tail) && tail.bHasMessage && tail.eRole == XLLM_ROLE_ASSISTANT;
        } else if (scenario == 55) {
            xllm_session_summary summary;
            ok = xllmSessionSnapshotGetSummary(snap, &summary) && !summary.sText;
        } else if (scenario == 56) {
            ok = xllmSessionSnapshotPendingToolCallCount(snap) == 1;
        } else if (scenario == 57) {
            xllm_pending_tool_call pending;
            ok = xllmSessionSnapshotPendingToolCallAt(snap, 0, &pending) &&
                 xrtUtf8Count(xrtStrView(pending.sName)) == 3;
        } else if (scenario == 58) {
            xllm_file_ledger ledger;
            ok = xllmSessionSnapshotGetFileLedger(snap, &ledger) && ledger.iReadFileCount &&
                 xrtUtf8Count(xrtStrView(ledger.psReadFiles[0])) == 6;
        } else if (scenario == 59) {
            xllm_request ready;
            xllmRequestInit(&ready);
            ok = xllmSessionSnapshotBuildRequest(snap, &ready, &issue) && ready.iMessageCount == 3;
            xllmRequestUnit(&ready);
        } else if (scenario == 60) {
            ok = xllmSessionSnapshotBuildRequest(snap, &target, &issue) && target.iMessageCount == 3;
        } else if (scenario == 61) {
            ok = !xllmSessionSnapshotBuildRequest(snap, &target, &issue) &&
                 issue.eCode == XLLM_ERROR_PROTOCOL && target.iMessageCount == 1;
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 53) {
        if (out.sSummaryStyle) xrtFree((void*)out.sSummaryStyle);
        if (out.sSnapshotPath) xrtFree((void*)out.sSnapshotPath);
    }
    xllmSessionSnapshotRelease(snap);
    xllmRequestUnit(&target);
    xllmMessageUnit(&tool);
    xllmSessionDestroy(source);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

/* The caller and the provider can use distinct C runtimes. Both sides
 * return the normalization buffer to the allocating provider. */
static int compactReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_session_config config;
    xllmSessionConfigInit(&config);
    config.uContextWindowTokens = 8000;
    config.uMaxOutputTokens = 1000;
    config.uOutputReserveTokens = 1000;
    config.uSafetyReserveTokens = 500;
    config.uKeepRecentTokens = 1;
    xllm_error issue;
    xllm_session* source = xllmSessionCreate(&config, &issue);
    uint64_t turn = xllmSessionBeginTurn(source);
    bool ok = source && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "old request", 0) &&
              xllmSessionAddText(source, turn, XLLM_ROLE_ASSISTANT, "old reply", 0);
    turn = xllmSessionBeginTurn(source);
    ok = ok && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "recent request", 0) &&
         xllmSessionAddText(source, turn, XLLM_ROLE_ASSISTANT, "recent reply", 0);
    xllm_session* owner = xllmSessionFork(source, &issue);
    xllm_compaction* txn = xllmSessionPrepareCompaction(owner, true, &issue);
    xllm_compaction_quality quality = {0};
    xllm_usage usage = {.uInputTokens = 401, .uOutputTokens = 118};
    const char* candidate = "The user needs a plain text export. Save the current filtered rows in order and retain the header. The export already works with an empty selection. Next, check the row order and the output name with the user before publishing. Keep the current column names, the input order and the original Unicode text when generating the new document.";
    char* normalized = NULL;
    ok = ok && owner && txn && xllmCompactionNormalizeSummary(txn, candidate, &normalized, &issue);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        if (scenario == 79) {
            bool did = true;
            ok = xllmSessionMaybeCompact(source, &did, &issue) && !did;
        } else if (scenario == 80) {
            ok = !xllmSessionPrepareCompaction(source, false, &issue) && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        } else if (scenario == 81) {
            ok = !xllmSessionPrepareCompactionWithBudget(source, true, 1, &issue);
        } else if (scenario == 82) {
            xllm_compaction* plan = xllmSessionPrepareCompaction(source, true, &issue);
            ok = plan && xllmCompactionThroughSequence(plan) == 2;
            xllmCompactionDestroy(plan);
        } else if (scenario == 83) {
            xllm_compaction* plan = xllmSessionPrepareCompactionWithBudget(source, true, 2048, &issue);
            ok = plan && xllmCompactionBegin(plan, &issue) && xllmCompactionAbort(plan, &issue);
            xllmCompactionDestroy(plan);
        } else if (scenario == 84) {
            ok = xllmCompactionEstimatedTokens(txn) == 148;
        } else if (scenario == 85) {
            ok = xrtUtf8Count(xrtStrView(xllmCompactionPrompt(txn))) > 0;
        } else if (scenario == 86) {
            ok = xllmCompactionSetUsage(txn, &usage);
        } else if (scenario == 87) {
            xllm_compaction_quality record = {0};
            ok = !record.bAccepted;
        } else if (scenario == 88) {
            ok = xllmCompactionEvaluateSummary(txn, candidate, &quality, &issue) && !quality.bAccepted;
        } else if (scenario == 89) {
            char* text = NULL;
            ok = xllmCompactionNormalizeSummary(txn, candidate, &text, &issue) && text;
            xl6SessionFreeSummary(text);
        } else if (scenario == 90) {
            char* text = NULL;
            ok = !xllmCompactionNormalizeSummary(txn, "short", &text, &issue) && !text;
        } else if (scenario == 91) {
            ok = xrtUtf8Count(xrtStrView(normalized)) == 1017;
        } else if (scenario == 92) {
            ok = xllmCompactionEvaluateSummary(txn, normalized, &quality, &issue) && quality.bAccepted;
        } else if (scenario == 93) {
            ok = !xllmSessionCommitCompaction(owner, txn, candidate, &issue) && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        } else if (scenario == 94) {
            xllm_session* local = xllmSessionFork(source, &issue);
            xllm_compaction* plan = xllmSessionPrepareCompaction(local, true, &issue);
            ok = local && plan && xllmSessionCommitCompaction(local, plan, normalized, &issue);
            xllmCompactionDestroy(plan);
            xllmSessionDestroy(local);
        } else if (scenario == 95) {
            xllm_session* local = xllmSessionFork(source, &issue);
            xllm_compaction* plan = xllmSessionPrepareCompaction(local, true, &issue);
            ok = local && plan && xllmSessionCommitCompaction(local, plan, normalized, &issue);
            xllmCompactionDestroy(plan);
            xllmSessionDestroy(local);
        } else if (scenario == 96) {
            xllm_session* local = xllmSessionFork(source, &issue);
            ok = local && xllmSessionOverflowLadder(local, &issue);
            xllmSessionDestroy(local);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xl6SessionFreeSummary(normalized);
    xllmCompactionDestroy(txn);
    xllmSessionDestroy(owner);
    xllmSessionDestroy(source);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static int viewReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session* writer = xllmSessionCreate(NULL, &issue);
    xllm_session* peer = xllmSessionCreate(NULL, &issue);
    bool ok = writer && peer;
    uint64_t turn = ok ? xllmSessionBeginTurn(writer) : 0;
    char payload[4097];
    memset(payload, 'a', 4096);
    payload[4096] = 0;
    if (scenario == 113 || scenario == 114) {
        for (int i = 0; i < 9; ++i)
            ok = ok && xllmSessionAddText(writer, turn, XLLM_ROLE_USER, payload, 0);
    } else ok = ok && xllmSessionAddText(writer, turn, XLLM_ROLE_USER, "one", 0);
    ok = ok && xllmSessionAddText(peer, xllmSessionBeginTurn(peer), XLLM_ROLE_USER, "two", 0);
    xllm_session_snapshot* snap = ok ? xllmSessionSnapshotCreate(peer, &issue) : NULL;
    ok = ok && snap;
    if (scenario == 117) {
        xllm_usage usage = {.uInputTokens = 400000, .uTotalTokens = 400000};
        ok = ok && xllmSessionRecordUsage(writer, &usage);
    }
    xllm_request ready;
    xllmRequestInit(&ready);
    if (scenario == 119) ok = ok && xllmSessionBuildRequest(writer, &ready, &issue);
    if (scenario >= 120) ok = ok && xllmSessionBuildRequestView(writer, &ready, &issue);
    if (scenario == 121) ok = ok && xllmSessionBuildRequestView(peer, &ready, &issue);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        if (scenario >= 119) {
            /* Keep the native load observable even in an optimized build. */
            ok = ((volatile xllm_request*)&ready)->iMessageCount == (scenario == 121 ? 2u : 1u);
            continue;
        }
        xllm_request request;
        xllmRequestInit(&request);
        if (scenario == 111 || scenario == 113)
            ok = xllmSessionBuildRequestView(writer, &request, &issue) && request.iMessageCount == (scenario == 113 ? 9u : 1u);
        else if (scenario == 112 || scenario == 114)
            ok = xllmSessionBuildRequest(writer, &request, &issue) && request.iMessageCount == (scenario == 114 ? 9u : 1u);
        else if (scenario == 115 || scenario == 116)
            ok = xllmSessionBuildRequestView(writer, &request, &issue) &&
                 xllmSessionBuildRequestView(scenario == 115 ? writer : peer, &request, &issue) && request.iMessageCount == 2;
        else if (scenario == 117)
            ok = !xllmSessionBuildRequestView(writer, &request, &issue) && issue.eCode == XLLM_ERROR_PROTOCOL && !request.iMessageCount;
        else if (scenario == 118)
            ok = xllmSessionBuildRequestView(writer, &request, &issue) &&
                 xllmSessionSnapshotBuildRequest(snap, &request, &issue) && request.iMessageCount == 1;
        else ok = false;
        xllmRequestUnit(&request);
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xllmRequestUnit(&ready);
    xllmSessionSnapshotRelease(snap);
    xllmSessionDestroy(peer);
    xllmSessionDestroy(writer);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xllm_sessionReference(size_t count, int scenario, XllmSessionSample* sample)
{
    if (scenario >= 111) return viewReference(count, scenario, sample);
    if (scenario >= 79) return compactReference(count, scenario, sample);
    if (scenario >= 47) return snapshotReference(count, scenario, sample);
    if (scenario >= 25) return ledgerReference(count, scenario, sample);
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

int xllm_sessionResponseReference(size_t count, const xllm_response* response, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session* session = xllmSessionCreate(NULL, &issue);
    if (!session) return 0;
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; i < count && ok; ++i) {
        uint64_t turn = xllmSessionBeginTurn(session);
        ok = turn && xllmSessionBeginModelCall(session, &issue) &&
             xllmSessionAddAssistantResponse(session, turn, response) && xllmSessionClear(session, &issue);
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xllmSessionDestroy(session);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xllm_sessionStorageReference(size_t count, int scenario, const char* filename, const char* journal,
                                  const char* destination, const void* state, size_t stateSize,
                                  const void* tail, size_t tailSize, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session_config config;
    xllmSessionConfigInit(&config);
    config.sSummaryStyle = "coding";
    xllm_session_restore_options options, initial, limited, expired, cancelled;
    xllmSessionRestoreOptionsInit(&options);
    initial = limited = expired = cancelled = options;
    initial.pConfigIfNew = &config;
    limited.iMaxSnapshotBytes = 1;
    expired.uDeadline = 1;
    xcancel* token = xrtCancelCreate();
    if (!token) return 0;
    xrtCancelRequest(token);
    cancelled.pCancel = token;
    size_t pathLength = xrtUtf8Count(xrtStrView(journal));
    xllm_session* writer = (scenario == 75 || scenario == 76) ? xllmSessionCreate(NULL, &issue)
        : xllmSessionRecover(filename, journal, NULL, &issue);
    bool ok = writer != NULL;
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 62) {
            xllm_session_restore_options local;
            xllmSessionRestoreOptionsInit(&local);
            ok = local.uMaxDepth == 64;
        } else if (scenario == 63) {
            xllm_session* local = xllmSessionRestore(NULL, 0, NULL, 0, NULL, &issue);
            ok = local && xllmSessionEntryCount(local) == 0;
            xllmSessionDestroy(local);
        } else if (scenario == 64) {
            xllm_session* local = xllmSessionRestore(NULL, 0, NULL, 0, &initial, &issue);
            ok = local && xllmSessionEntryCount(local) == 0;
            xllmSessionDestroy(local);
        } else if (scenario == 65) {
            xllm_session* local = xllmSessionRestore(state, stateSize, NULL, 0, &options, &issue);
            ok = local && xllmSessionEntryCount(local) == 1;
            xllmSessionDestroy(local);
        } else if (scenario == 66) {
            xllm_session* local = xllmSessionRestore(state, stateSize, tail, tailSize, &options, &issue);
            ok = local && xllmSessionEntryCount(local) == 2;
            xllmSessionDestroy(local);
        } else if (scenario == 67) {
            ok = !xllmSessionRestore(state, stateSize, tail, tailSize, &limited, &issue) &&
                 issue.eCode == XLLM_ERROR_LIMIT;
        } else if (scenario == 68) {
            ok = !xllmSessionRestore(state, stateSize, tail, tailSize, &expired, &issue) &&
                 issue.eCode == XLLM_ERROR_TIMEOUT;
        } else if (scenario == 69) {
            ok = !xllmSessionRestore(state, stateSize, tail, tailSize, &cancelled, &issue) &&
                 issue.eCode == XLLM_ERROR_CANCELLED;
        } else if (scenario == 70) {
            ok = !xllmSessionRestore(NULL, 0, "{", 1, &options, &issue) && issue.eCode == XLLM_ERROR_PARSE;
        } else if (scenario == 71) {
            ok = xrtUtf8Count(xrtStrView(xllmSessionJournalPath(writer))) == pathLength;
        } else if (scenario == 72) {
            ok = !xllmSessionGetLastPersistenceError(writer, &issue);
        } else if (scenario == 73) {
            ok = xllmSessionSave(writer, destination, &issue);
        } else if (scenario == 74) {
            xllm_session* local = xllmSessionLoad(filename, &issue);
            ok = local && xllmSessionEntryCount(local) == 1;
            xllmSessionDestroy(local);
        } else if (scenario == 75) {
            xllm_session* local = xllmSessionRecover(filename, journal, NULL, &issue);
            ok = local && xllmSessionEntryCount(local) == 2;
            xllmSessionDestroy(local);
        } else if (scenario == 76) {
            ok = xllmSessionEnableJournal(writer, destination, &issue);
            xllmSessionDisableJournal(writer);
        } else if (scenario == 77) {
            ok = xllmSessionFlushJournal(writer, &issue);
        } else if (scenario == 78) {
            ok = xllmSessionAddText(writer, 1, XLLM_ROLE_USER, "next", 0) &&
                 xllmSessionCheckpoint(writer, destination, &issue);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xllmSessionDestroy(writer);
    xrtCancelDestroy(token);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static bool statusEvent(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_RESPONSE_DONE || event->as.tResponse.uHttpStatus == 200;
}

static const xllm_stream_callbacks streamEvents = {.OnEvent = statusEvent};

int xllm_sessionDriverReference(size_t count, int scenario, const char* url, XllmSessionSample* sample)
{
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = url;
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    config.uMaxAttempts = 1;
    config.uTimeoutMs = 4500;
    xllm_error issue;
    xllmErrorInit(&issue);
    xllm_client* client = xllmClientCreate(&config, &issue);
    xllm_client* second = xllmClientCreate(&config, &issue);
    xllm_session* owner = xllmSessionCreateBound(NULL, client, &issue);
    xllm_session* peer = xllmSessionCreateBound(NULL, second, &issue);
    xllm_session* empty = xllmSessionCreate(NULL, &issue);
    xllm_request request;
    xllmRequestInit(&request);
    bool ok = client && second && owner && peer && empty &&
              xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hello");
    if (scenario == 107) xllmRequestSetDeadline(&request, 0);
    if (scenario != 110 && scenario != 172 && ok) {
        uint64_t turn = xllmSessionBeginTurn(owner);
        ok = turn && xllmSessionAddText(owner, turn, XLLM_ROLE_USER, "hello", 0);
    }
    if (scenario == 102) ok = ok && xllmSessionBeginModelCall(owner, &issue);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 97) {
            xllm_session* trial = xllmSessionCreateBound(NULL, client, &issue);
            ok = trial && xllmSessionHasDriver(trial);
            xllmSessionDestroy(trial);
        } else if (scenario == 98) {
            ok = xllmSessionBindClient(owner, client);
        } else if (scenario == 99) {
            ok = xllmSessionBindClient(owner, second) && xllmSessionBindClient(owner, client);
        } else if (scenario == 100) {
            ok = xllmSessionForwardDriver(owner, peer) && xllmSessionBindClient(owner, client);
        } else if (scenario == 101) {
            ok = !xllmSessionForwardDriver(owner, empty);
        } else if (scenario == 102) {
            ok = !xllmSessionBindClient(owner, second);
        } else if (scenario == 103) {
            xllm_session* branch = xllmSessionFork(owner, &issue);
            ok = branch && xllmSessionHasDriver(branch);
            xllmSessionDestroy(branch);
        } else if (scenario == 104) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionDispatchRequest(empty, &request, NULL, &response, &issue);
            ok = status == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
            xllmResponseDestroy(response);
        } else if (scenario == 105) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionComplete(empty, NULL, &response, &issue);
            ok = status == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
            xllmResponseDestroy(response);
        } else if (scenario == 106) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionSend(empty, "hello", NULL, &response, &issue);
            ok = status == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
            xllmResponseDestroy(response);
            ok = ok && xllmSessionClear(empty, &issue);
        } else if (scenario == 107) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionDispatchRequest(owner, &request, NULL, &response, &issue);
            ok = status == XLLM_RESULT_TIMEOUT && issue.eCode == XLLM_ERROR_TIMEOUT;
            xllmResponseDestroy(response);
        } else if (scenario == 108 || scenario == 170) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionDispatchRequest(
                owner, &request, scenario == 170 ? &streamEvents : NULL, &response, &issue);
            ok = status == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_NONE;
            xllmResponseDestroy(response);
        } else if (scenario == 109 || scenario == 171) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionComplete(owner, scenario == 171 ? &streamEvents : NULL, &response, &issue);
            ok = status == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_NONE;
            xllmResponseDestroy(response);
        } else if (scenario == 110 || scenario == 172) {
            xllm_response* response = NULL;
            xllm_result status = xllmSessionSend(owner, "hello", scenario == 172 ? &streamEvents : NULL, &response, &issue);
            ok = status == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_NONE;
            xllmResponseDestroy(response);
            ok = ok && xllmSessionClear(owner, &issue);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 102) ok = ok && xllmSessionAbortModelCall(owner, &issue);
    xllmRequestUnit(&request);
    xllmSessionDestroy(empty);
    xllmSessionDestroy(peer);
    xllmSessionDestroy(owner);
    xllmClientDestroy(second);
    xllmClientDestroy(client);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static bool noList(void* context, xllm_request* request)
{
    (void)context;
    (void)request;
    return false;
}

static bool listCount(void* context, xllm_request* request)
{
    (void)context;
    return xllmRequestAddTool(request, "count", "count", "{\"type\":\"object\"}", false);
}

static bool countResult(void* context, const xllm_tool_call* call, const xllm_executor_ctx* settings,
                        xllm_executor_result* output)
{
    (void)context;
    (void)call;
    (void)settings;
    output->sContent = "count = 1";
    output->bSuccess = true;
    return true;
}

static bool imageResult(void* context, const xllm_tool_call* call, const xllm_executor_ctx* settings,
                        xllm_executor_result* output)
{
    (void)context;
    (void)call;
    (void)settings;
    output->sContent = "count = 1";
    output->bSuccess = true;
    output->pImageBytes = (const unsigned char*)"a\0b";
    output->iImageSize = 3;
    output->sImageMime = "image/png";
    return true;
}

static bool noResult(void* context, const xllm_tool_call* call, const xllm_executor_ctx* settings,
                     xllm_executor_result* output)
{
    (void)context;
    (void)call;
    (void)settings;
    (void)output;
    return false;
}

static bool pauseRound(xllm_session* session, uint32_t round, const xllm_response* response,
                       size_t pending, void* context)
{
    (void)session;
    (void)round;
    (void)response;
    (void)pending;
    (void)context;
    return false;
}

int xllm_sessionRunReference(size_t count, int scenario, const char* url, XllmSessionSample* sample)
{
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = url;
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    config.uMaxAttempts = 1;
    config.uTimeoutMs = 4500;
    xllm_error issue;
    xllm_client* client = xllmClientCreate(&config, &issue);
    xllm_session* owner = xllmSessionCreateBound(NULL, client, &issue);
    xllm_session* empty = xllmSessionCreate(NULL, &issue);
    xllm_message tool;
    xllmMessageInit(&tool, XLLM_ROLE_ASSISTANT);
    bool ok = client && owner && empty && xllmMessageAddToolCall(&tool, "c1", "count", "{}");
    xllm_run_policy policy;
    xllmRunPolicyInit(&policy);
    policy.uDeadline = 1;
    xllm_executor executor;
    xllmExecutorInit(&executor);
    executor.pListTools = scenario >= 130 ? listCount : noList;
    executor.pExecute = scenario == 129 ? imageResult : (scenario >= 128 ? countResult : noResult);
    xllm_run_policy loop;
    xllmRunPolicyInit(&loop);
    loop.sModel = "override";
    xllm_run_policy paused = loop;
    paused.pOnRound = pauseRound;
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xllm_run_summary output;
        xllm_result result;
        if (scenario == 122) {
            xllm_run_policy local;
            xllmRunPolicyInit(&local);
            ok = local.uDeadline == 0 && local.uMaxRounds == 0;
            continue;
        } else if (scenario == 123 || scenario == 124) {
            result = xllmSessionRunWithTools(scenario == 123 ? empty : owner,
                scenario == 123 ? "one" : NULL, &executor, NULL, NULL, &output, &issue);
            ok = result == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        } else if (scenario == 125) {
            result = xllmSessionRunWithTools(owner, "one", &executor, NULL, &policy, &output, &issue);
            ok = result == XLLM_RESULT_TIMEOUT && issue.eCode == XLLM_ERROR_TIMEOUT;
        } else if (scenario == 126) {
            result = xllmSessionRunWithTools(owner, "one", &executor, NULL, NULL, &output, &issue);
            ok = result == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_UPSTREAM;
        } else if (scenario <= 129) {
            uint64_t turn = xllmSessionBeginTurn(owner);
            ok = turn && xllmSessionAddText(owner, turn, XLLM_ROLE_USER, "one", 0) &&
                 xllmSessionAddMessage(owner, turn, &tool, 0);
            result = xllmSessionRunWithTools(owner, NULL, &executor, NULL, &policy, &output, &issue);
            if (scenario == 127)
                ok = ok && result == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_UPSTREAM;
            else
                ok = ok && result == XLLM_RESULT_TIMEOUT && output.uToolCalls == 1;
        } else {
            if (scenario == 131) {
                result = xllmSessionRunWithTools(owner, "one", &executor, NULL, &paused, &output, &issue);
                ok = result == XLLM_RESULT_OK && output.bStoppedByPolicy;
                xllmRunSummaryUnit(&output);
            }
            result = xllmSessionRunWithTools(owner, scenario == 131 ? NULL : "one", &executor,
                                              scenario == 173 ? &streamEvents : NULL, &loop, &output, &issue);
            ok = ok && result == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_NONE &&
                 output.uToolCalls == 1 && output.uRounds == (scenario == 131 ? 1u : 2u);
        }
        xllmRunSummaryUnit(&output);
        if (scenario >= 125) ok = ok && xllmSessionClear(owner, &issue);
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    xllmMessageUnit(&tool);
    xllmSessionDestroy(empty);
    xllmSessionDestroy(owner);
    xllmClientDestroy(client);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

typedef struct HookCount {
    size_t entries;
    bool valid;
} HookCount;

static void countEntry(xllm_session* writer, const xllm_session_event* event, void* data)
{
    (void)writer;
    if (event->eType == XLLM_SESSION_EVENT_ENTRY_ADDED) ++((HookCount*)data)->entries;
}

static void checkEntry(xllm_session* writer, const xllm_session_event* event, void* data)
{
    (void)writer;
    HookCount* count = data;
    if (event->eType == XLLM_SESSION_EVENT_ENTRY_ADDED) {
        if (!event->pStats || event->pStats->uEntryCount != 1) count->valid = false;
        ++count->entries;
    }
}

static xllm_render_action keepWork(xllm_session* writer, uint64_t sequence, uint64_t turn, uint32_t flags,
                                    xllm_message* work, void* data)
{
    (void)writer;
    (void)sequence;
    (void)turn;
    (void)flags;
    (void)work;
    (void)data;
    return XLLM_RENDER_KEEP;
}

static xllm_render_action skipWork(xllm_session* writer, uint64_t sequence, uint64_t turn, uint32_t flags,
                                    xllm_message* work, void* data)
{
    (void)writer;
    (void)sequence;
    (void)turn;
    (void)flags;
    (void)work;
    (void)data;
    return XLLM_RENDER_SKIP;
}

static xllm_render_action editWork(xllm_session* writer, uint64_t sequence, uint64_t turn, uint32_t flags,
                                    xllm_message* work, void* data)
{
    (void)writer;
    (void)sequence;
    (void)turn;
    (void)flags;
    if (!xllmMessageSetContent(work, "edited")) ((HookCount*)data)->valid = false;
    return XLLM_RENDER_MODIFIED;
}

static bool keepBridge(xllm_session* writer, const xllm_session_summary* summary, xllm_message* work, void* data)
{
    (void)writer;
    (void)summary;
    (void)work;
    (void)data;
    return true;
}

static bool addTail(xllm_session* writer, xllm_request* request, void* data)
{
    (void)writer;
    (void)data;
    return xllmRequestAddTextMessage(request, XLLM_ROLE_USER, "tail");
}

static bool refuseTail(xllm_session* writer, xllm_request* request, void* data)
{
    (void)writer;
    (void)request;
    (void)data;
    return false;
}

int xllm_sessionHooksReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_error issue;
    xllm_session* writer = xllmSessionCreate(NULL, &issue);
    HookCount seen = {0, true};
    xllm_session_hooks events = {.pOnEvent = countEntry, .pUserData = &seen};
    xllm_session_hooks all = {keepWork, keepBridge, addTail, countEntry, &seen, {0}};
    xllm_session_hooks active = {.pUserData = &seen};
    bool ok = writer != NULL;
    if (scenario >= 138) {
        uint64_t turn = xllmSessionBeginTurn(writer);
        ok = ok && turn && xllmSessionAddText(writer, turn, XLLM_ROLE_USER, "text", 0);
    }
    if (scenario == 136 || scenario == 143) active.pOnEvent = countEntry;
    if (scenario == 137) active.pOnEvent = checkEntry;
    if (scenario == 138) active.pRenderMessage = keepWork;
    if (scenario == 139) active.pRenderMessage = skipWork;
    if (scenario == 140) active.pRenderMessage = editWork;
    if (scenario == 141) active.pRenderComplete = addTail;
    if (scenario == 142) active.pRenderComplete = refuseTail;
    if (scenario >= 136) ok = ok && xllmSessionSetHooks(writer, &active);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 132) {
            ok = xllmSessionSetHooks(writer, NULL);
        } else if (scenario == 133 || scenario == 134) {
            ok = xllmSessionSetHooks(writer, scenario == 133 ? &events : &all) &&
                 xllmSessionSetHooks(writer, NULL);
        } else if (scenario == 135) {
            ok = xllmSessionSetHooks(writer, (i & 1) ? &all : &events);
        } else if (scenario == 136 || scenario == 137) {
            uint64_t turn = xllmSessionBeginTurn(writer);
            ok = turn && xllmSessionAddText(writer, turn, XLLM_ROLE_USER, "text", 0) &&
                 xllmSessionClear(writer, &issue);
        } else if (scenario == 143) {
            xllm_session* child = xllmSessionFork(writer, &issue);
            ok = child && xllmSessionEntryCount(child) == 1;
            xllmSessionDestroy(child);
        } else {
            xllm_request request;
            xllmRequestInit(&request);
            bool built = xllmSessionBuildRequestView(writer, &request, &issue);
            size_t expected = scenario == 139 ? 0u : (scenario == 141 ? 2u : 1u);
            ok = request.iMessageCount == expected && (scenario == 142
                ? (!built && issue.eCode == XLLM_ERROR_HOOK) : built);
            xllmRequestUnit(&request);
        }
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 136 || scenario == 137) ok = ok && seen.entries == count;
    xllmSessionDestroy(writer);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok && seen.valid;
}

static xllm_compact_decision decideWork(xllm_session* writer, const xllm_session_stats* stats, void* data)
{
    (void)data;
    return xllmSessionDefaultCompactionOps()->pShouldCompact(writer, stats, NULL);
}

static xllm_compact_decision vetoWork(xllm_session* writer, const xllm_session_stats* stats, void* data)
{
    (void)writer;
    if (stats->ePressure >= XLLM_SESSION_PRESSURE_COMPACT) ++*(size_t*)data;
    return XLLM_COMPACT_NO;
}

static bool cutWork(xllm_session* writer, uint64_t previous, xllm_compaction_plan* plan, void* data)
{
    (void)writer;
    (void)data;
    if (previous) return false;
    plan->uThroughSequence = 2;
    return true;
}

static bool refuseCut(xllm_session* writer, uint64_t previous, xllm_compaction_plan* plan, void* data)
{
    (void)writer;
    (void)previous;
    (void)plan;
    (void)data;
    return false;
}

static bool writeWork(xllm_session* writer, uint64_t from, uint64_t to, char** text, void* data)
{
    (void)data;
    return xllmSessionDefaultCompactionOps()->pSerialize(writer, from, to, text, NULL);
}

static bool frameWork(xllm_session* writer, const char* previous, const char* body, char** prompt, void* data)
{
    (void)data;
    return xllmSessionDefaultCompactionOps()->pBuildPrompt(writer, previous, body, prompt, NULL);
}

/* Use the provider's serializer as a deterministic offline summary.
 * The producer and the eventual free share one allocator on both platforms. */
static bool localWork(xllm_session* writer, const char* prompt, char** text, xllm_usage* usage, void* data)
{
    (void)data;
    usage->uInputTokens = 30;
    usage->uOutputTokens = 5;
    usage->uTotalTokens = 35;
    return strlen(prompt) != 0 && xllmSessionDefaultCompactionOps()->pSerialize(writer, 0, 2, text, NULL);
}

static bool acceptWork(xllm_session* writer, const char* text, xllm_compaction_quality* report, void* data)
{
    (void)writer;
    (void)data;
    *report = (xllm_compaction_quality){.uSummaryBytes = strlen(text)};
    report->bAccepted = report->uSummaryBytes != 0;
    return true;
}

static void observeWork(xllm_session* writer, const xllm_session_summary* summary, void* data)
{
    (void)writer;
    if (summary->uThroughSequence == 2) ++*(size_t*)data;
}

int xllm_sessionStrategyReference(size_t count, int scenario, XllmSessionSample* sample)
{
    xllm_session_config config;
    xllmSessionConfigInit(&config);
    config.uContextWindowTokens = 8000;
    config.uMaxOutputTokens = 1000;
    config.uOutputReserveTokens = 1000;
    config.uSafetyReserveTokens = 500;
    config.uKeepRecentTokens = 1;
    xllm_error issue;
    xllm_session* source = xllmSessionCreate(&config, &issue);
    uint64_t turn = xllmSessionBeginTurn(source);
    bool ok = source && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "old request", 0) &&
              xllmSessionAddText(source, turn, XLLM_ROLE_ASSISTANT, "old reply", 0);
    turn = xllmSessionBeginTurn(source);
    ok = ok && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "recent request", 0) &&
         xllmSessionAddText(source, turn, XLLM_ROLE_ASSISTANT, "recent reply", 0);
    size_t seen = 0;
    xllm_compaction_ops one = {.pPlan = cutWork};
    xllm_compaction_ops all = {
        .pShouldCompact = decideWork, .pPlan = cutWork, .pSerialize = writeWork,
        .pBuildPrompt = frameWork, .pSummarize = localWork, .pEvaluate = acceptWork,
        .pOnCommitted = observeWork, .pUserData = &seen
    };
    xllm_compaction_ops active = {.pUserData = &seen};
    if (scenario == 149) active.pShouldCompact = vetoWork;
    if (scenario == 150) active.pPlan = cutWork;
    if (scenario == 151) active.pSerialize = writeWork;
    if (scenario == 152) active.pBuildPrompt = frameWork;
    if (scenario == 153) active.pPlan = refuseCut;
    if (scenario == 154) {
        active.pEvaluate = acceptWork;
        active.pOnCommitted = observeWork;
    }
    if (scenario == 155) active = all;
    if (scenario >= 149) ok = ok && xllmSessionSetCompactionOps(source, &active);
    xllm_usage usage = {.uInputTokens = 20000, .uTotalTokens = 20000};
    if (scenario == 149) ok = ok && xllmSessionRecordUsage(source, &usage);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 144) {
            const xllm_compaction_ops* ops = xllmSessionDefaultCompactionOps();
            ok = ops && !ops->pSummarize && !ops->pOnCommitted;
        } else if (scenario == 145) {
            ok = xllmSessionSetCompactionOps(source, NULL);
        } else if (scenario == 146 || scenario == 147) {
            ok = xllmSessionSetCompactionOps(source, scenario == 146 ? &one : &all) &&
                 xllmSessionSetCompactionOps(source, NULL);
        } else if (scenario == 148) {
            ok = xllmSessionSetCompactionOps(source, (i & 1) ? &all : &one);
        } else if (scenario == 149) {
            bool did = true;
            ok = xllmSessionMaybeCompact(source, &did, &issue) && !did;
        } else if (scenario < 154) {
            xllm_compaction* txn = xllmSessionPrepareCompaction(source, true, &issue);
            ok = scenario == 153 ? (!txn && issue.eCode == XLLM_ERROR_PROTOCOL)
                                 : (txn && xllmCompactionThroughSequence(txn) == 2);
            if (txn) xllmCompactionDestroy(txn);
        } else {
            xllm_session* forked = xllmSessionFork(source, &issue);
            if (scenario == 154) {
                xllm_compaction* txn = forked ? xllmSessionPrepareCompaction(forked, true, &issue) : NULL;
                ok = txn && xllmSessionCommitCompaction(forked, txn, "answer", &issue);
                if (txn) xllmCompactionDestroy(txn);
            } else {
                bool did = false;
                ok = forked && xllmSessionRecordUsage(forked, &usage) &&
                     xllmSessionMaybeCompact(forked, &did, &issue) && did;
            }
            xllmSessionDestroy(forked);
        }
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 149 || scenario >= 154) ok = ok && seen == count;
    xllmSessionDestroy(source);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static xllm_result testTimeout(void* data, const xllm_request* request, const xllm_stream_callbacks* stream,
                               xllm_response** output, xllm_error* issue)
{
    (void)data;
    (void)request;
    (void)stream;
    (void)output;
    issue->eCode = XLLM_ERROR_TIMEOUT;
    return XLLM_RESULT_TIMEOUT;
}

static xllm_result testRead(void* data, const xllm_request* request, const xllm_stream_callbacks* stream,
                            xllm_response** output, xllm_error* issue)
{
    (void)data;
    (void)stream;
    (void)output;
    if (request->iMessageCount != 1 || strcmp(request->pMessages[0].sContent, "hello"))
        return XLLM_RESULT_ERROR;
    issue->eCode = XLLM_ERROR_TIMEOUT;
    memcpy(issue->sMessage, "timeout", sizeof("timeout"));
    return XLLM_RESULT_TIMEOUT;
}

static xllm_result testProxy(void* data, const xllm_request* request, const xllm_stream_callbacks* stream,
                             xllm_response** output, xllm_error* issue)
{
    return xllmClientComplete(data, request, stream, output, issue);
}

/* Both packaged consumers use the same provider-side test builder for
 * synthetic replies. It is the allocator boundary for these two rows. */
static xllm_result testText(void* data, const xllm_request* request, const xllm_stream_callbacks* stream,
                            xllm_response** output, xllm_error* issue)
{
    (void)data;
    (void)request;
    (void)stream;
    (void)issue;
    const xllm_message answer = {.eRole = XLLM_ROLE_ASSISTANT, .sContent = "reply"};
    xllm_usage usage = {.uInputTokens = 3, .uOutputTokens = 2, .uTotalTokens = 5};
    return xl6XllmReplyCopy(output, &answer, &usage, XLLM_FINISH_STOP) ? XLLM_RESULT_OK : XLLM_RESULT_ERROR;
}

static xllm_result testTools(void* data, const xllm_request* request, const xllm_stream_callbacks* stream,
                             xllm_response** output, xllm_error* issue)
{
    (void)request;
    (void)stream;
    (void)issue;
    xllm_usage usage = {0};
    return xl6XllmReplyCopy(output, data, &usage, XLLM_FINISH_TOOL_CALLS) ? XLLM_RESULT_OK : XLLM_RESULT_ERROR;
}

int xllm_sessionTestReference(size_t count, int scenario, const char* url, XllmSessionSample* sample)
{
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = url;
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    config.uMaxAttempts = 1;
    config.uTimeoutMs = 4500;
    xllm_error issue;
    xllm_client* client = xllmClientCreate(&config, &issue);
    xllm_session* source = xllmSessionCreateForTest(NULL, testTimeout, NULL, &issue);
    xllm_session* target = xllmSessionCreate(NULL, &issue);
    xllm_request request;
    xllmRequestInit(&request);
    xllm_message assistant;
    xllmMessageInit(&assistant, XLLM_ROLE_ASSISTANT);
    bool ok = client && source && target && xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hello") &&
              xllmMessageAddToolCall(&assistant, "a", "count", "{}");
    if (scenario == 162 || scenario == 165) {
        uint64_t turn = xllmSessionBeginTurn(source);
        ok = ok && turn && xllmSessionAddText(source, turn, XLLM_ROLE_USER, "hello", 0);
    }
    if (scenario == 162) ok = ok && xllmSessionBeginModelCall(source, &issue);
    if (scenario == 164) ok = ok && xllmSessionSetTestCall(source, testRead, NULL);
    if (scenario == 167) ok = ok && xllmSessionSetTestCall(source, testText, NULL);
    if (scenario == 168) ok = ok && xllmSessionSetTestCall(source, testTools, &assistant);
    if (scenario == 169) ok = ok && xllmSessionSetTestCall(source, testProxy, client);
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 156) {
            xllm_session* local = xllmSessionCreateForTest(NULL, testTimeout, NULL, &issue);
            ok = local && xllmSessionHasDriver(local);
            xllmSessionDestroy(local);
        } else if (scenario == 157) {
            ok = xllmSessionSetTestCall(target, testTimeout, NULL) && xllmSessionSetTestCall(target, NULL, NULL);
        } else if (scenario == 158) {
            ok = xllmSessionSetTestCall(source, (i & 1) ? testTimeout : testRead, NULL);
        } else if (scenario == 159) {
            ok = xllmSessionForwardDriver(target, source) && xllmSessionSetTestCall(target, NULL, NULL);
        } else if (scenario == 160 || scenario == 161) {
            xllm_session* child = xllmSessionFork(source, &issue);
            ok = child && xllmSessionHasDriver(child);
            if (scenario == 161) ok = ok && xllmSessionBindClient(child, client);
            xllmSessionDestroy(child);
        } else if (scenario == 162) {
            ok = !xllmSessionSetTestCall(source, testRead, NULL);
        } else {
            xllm_response* response = NULL;
            xllm_result status;
            if (scenario == 165) status = xllmSessionComplete(source, NULL, &response, &issue);
            else if (scenario == 166) status = xllmSessionSend(source, "hello", NULL, &response, &issue);
            else status = xllmSessionDispatchRequest(source, &request, NULL, &response, &issue);
            if (scenario < 167) ok = status == XLLM_RESULT_TIMEOUT && issue.eCode == XLLM_ERROR_TIMEOUT;
            else ok = status == XLLM_RESULT_OK && response &&
                      (scenario == 168 ? response->iToolCallCount == 1 : response->tUsage.uTotalTokens == 5);
            xllmResponseDestroy(response);
            if (scenario == 166) ok = ok && xllmSessionClear(source, &issue);
        }
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    if (scenario == 162) ok = ok && xllmSessionAbortModelCall(source, &issue);
    xllmSessionDestroy(source);
    xllmSessionDestroy(target);
    xllmMessageUnit(&assistant);
    xllmRequestUnit(&request);
    xllmClientDestroy(client);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}
