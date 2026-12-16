#include "xlang_xllm_session.h"
#include "xllm_time.h"

#define XLLM_SESSION_IMPLEMENTATION
#include "../vendor/xllm-session.h"

/* NormalizeSummary returns malloc-owned text. Free it in the very same
 * provider, including when the caller is a separately linked module. */
void xl6SessionFreeSummary(char* summary)
{
    free(summary);
}

/* A complete record with uncertain durability puts the writer in recovery.
 * An abort cannot restore the old state then. Remove the active association
 * exactly as SessionDestroy would, leaving the writer in recovery. */
void xl6SessionDestroyCompaction(xllm_compaction* txn)
{
    xllm_session* writer = txn ? txn->pSession : NULL;
    if (writer && writer->eState == XLLM_SESSION_STATE_RECOVERY_REQUIRED &&
        writer->pActiveCompaction == txn) {
        writer->pActiveCompaction = NULL;
        txn->pSession = NULL;
    }
    xllmCompactionDestroy(txn);
}

/* Driver context for sessions created by this binding. The pinned provider
 * reads pTestCallData only for a non-null test proc, copies it in ForkAt,
 * and clears it on ForwardDriver without a test proc. In client-only mode
 * use that driver slot for the owner of the borrowed client. No callback,
 * lookup table, or extra allocation on an unbound session. */
struct XL6XllmClient;
struct XL6XllmClient* xl6SessionClientOwner(const xllm_session* writer)
{
    return writer && !writer->pTestCall ? writer->pTestCallData : NULL;
}

void xl6SessionSetClientOwner(xllm_session* writer, struct XL6XllmClient* owner)
{
    writer->pTestCallData = owner;
}

/* These calls can create and finish an internal transaction. When a
 * complete journal append needs recovery, preserve the recovery state, and
 * clear the writer's non-owning link after upstream has retired that
 * transaction. An existing manual transaction is never ours to detach. */
static inline void finishAutomatic(xllm_session* writer, bool manual)
{
    if (!manual && writer->eState == XLLM_SESSION_STATE_RECOVERY_REQUIRED)
        writer->pActiveCompaction = NULL;
}

bool xl6SessionNativeCompact(xllm_session* writer, bool* compacted, xllm_error* issue)
{
    bool manual = writer->pActiveCompaction != NULL;
    bool ok = xllmSessionMaybeCompact(writer, compacted, issue);
    finishAutomatic(writer, manual);
    return ok;
}

bool xl6SessionNativeLadder(xllm_session* writer, xllm_error* issue)
{
    bool manual = writer->pActiveCompaction != NULL;
    bool ok = xllmSessionOverflowLadder(writer, issue);
    finishAutomatic(writer, manual);
    return ok;
}

xllm_result xl6SessionNativeSend(xllm_session* writer, const char* text, const xllm_stream_callbacks* callbacks,
                                 xllm_response** response, xllm_error* issue)
{
    bool manual = writer->pActiveCompaction != NULL;
    xllm_result status = xllmSessionSend(writer, text, callbacks, response, issue);
    finishAutomatic(writer, manual);
    return status;
}

const uint64_t* xl6SessionRenderGeneration(const xllm_session* writer, const uint64_t** turn,
                                            const size_t** entries)
{
    *entries = &writer->iEntryCount;
    *turn = &writer->uCurrentTurn;
    return &writer->uRenderGeneration;
}

/* Executor storage belongs to this synchronous invocation. A result
 * handed back from the language must survive its callback and may be
 * reclaimed only on the next execution or at the end of the run. */
typedef struct XL6SessionRunState {
    const XL6SessionRunInput* input;
    xllm_session* writer;
    char* content;
    const unsigned char* image;
} XL6SessionRunState;

static bool listTools(void* data, xllm_request* request)
{
    XL6SessionRunState* state = data;
    xl6SessionCheckPrefix(state->writer, request, 0);
    if (!xllm_session__hook_enter(state->writer, NULL, "executor.list")) return false;
    bool ok = state->input->list(state->input->listData, request);
    xllm_session__hook_leave(state->writer);
    return ok;
}

static bool executeTool(void* data, const xllm_tool_call* call, const xllm_executor_ctx* context,
                        xllm_executor_result* output)
{
    XL6SessionRunState* state = data;
    if (!xllm_session__hook_enter(state->writer, NULL, "executor.execute")) return false;
    if (state->content) xrtFree(state->content);
    if (state->image) xrtFree((void*)state->image);
    bool ok = state->input->execute(state->input->executeData, call, context, output);
    state->content = output->sContent;
    state->image = output->pImageBytes;
    xllm_session__hook_leave(state->writer);
    return ok;
}

static bool guardRound(xllm_session* writer, uint32_t round, const xllm_response* response, size_t pending,
                       void* data)
{
    const XL6SessionRunInput* input = data;
    if (!xllm_session__hook_enter(writer, NULL, "executor.guard")) return false;
    bool ok = input->guard(input->guardData, writer, round, response, pending);
    xllm_session__hook_leave(writer);
    return ok;
}

xllm_result xl6SessionNativeRun(xllm_session* writer, const XL6SessionRunInput* input,
    const xllm_run_policy* options, xcancel* cancel, xllm_run_summary* summary, xllm_error* issue)
{
    XL6SessionRunState state = {input, writer, NULL, NULL};
    xllm_executor executor;
    xllmExecutorInit(&executor);
    executor.pListTools = listTools;
    executor.pExecute = executeTool;
    executor.pUserData = &state;
    xllm_run_policy policy;
    if (options) policy = *options;
    else xllmRunPolicyInit(&policy);
    policy.sModel = input->model;
    policy.pCancel = cancel;
    if (input->guard) {
        policy.pOnRound = guardRound;
        policy.pUserData = (void*)input;
    }
    bool manual = writer->pActiveCompaction != NULL;
    xllm_result result = xllmSessionRunWithTools(writer, input->prompt, &executor, NULL, &policy, summary, issue);
    if (state.content) xrtFree(state.content);
    if (state.image) xrtFree((void*)state.image);
    finishAutomatic(writer, manual);
    return result;
}

const xllm_session_hooks* xl6SessionNativeHooks(const xllm_session* writer)
{
    return writer ? writer->pHooks : NULL;
}

/* A transaction can emit events without a Session method on the call
 * stack. The writer is still needed after the callback returns. */
bool xl6SessionCanClose(void* raw)
{
    const xllm_session* writer = raw;
    if (!writer || !writer->bInHook) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

bool xl6CompactionCanCall(void* raw)
{
    return xl6SessionCanClose(((xllm_compaction*)raw)->pSession);
}

/* The provider always frees successful results with free(). Allocate in
 * this same translation unit. On failure keep any earlier output intact. */
bool xl6SessionOutputCopy(char** output, xstrview text)
{
    if (text.Size == SIZE_MAX || (text.Size && (!text.Data || memchr(text.Data, 0, text.Size)))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    char* next = xllm_session__malloc(text.Size + 1);
    if (!next) return false;
    if (text.Size) memcpy(next, text.Data, text.Size);
    next[text.Size] = 0;
    free(*output);
    *output = next;
    return true;
}

/* PrepareCompaction does not consume a failed serializer or prompt
 * output. Summarize has unconditional cleanup in the native auto loop. */
static inline bool finishText(bool ok, char** output)
{
    if (ok && *output) return true;
    free(*output);
    *output = NULL;
    return false;
}

static bool serializeCandidates(xllm_session* writer, uint64_t from, uint64_t to, char** output, void* data)
{
    const XL6SessionOps* ops = (const XL6SessionOps*)writer->pOps;
    return finishText(ops->serialize(writer, from, to, output, data), output);
}

static bool buildPrompt(xllm_session* writer, const char* previous, const char* candidates, char** output, void* data)
{
    const XL6SessionOps* ops = (const XL6SessionOps*)writer->pOps;
    return finishText(ops->prompt(writer, previous, candidates, output, data), output);
}

static bool evaluateSummary(xllm_session* writer, const char* text, xllm_compaction_quality* report, void* data)
{
    const XL6SessionOps* ops = (const XL6SessionOps*)writer->pOps;
    if (!ops->evaluate) return xllm_session__default_evaluate(writer, text, report, data);
    *report = (xllm_compaction_quality){0};
    return ops->evaluate(writer, text, report, data);
}

/* Identify a binding-owned table by the private evaluator installed below.
 * A native table can have arbitrary userdata and no trailing owner. */
const xllm_compaction_ops* xl6SessionNativeOps(const xllm_session* writer)
{
    const xllm_compaction_ops* ops = writer ? writer->pOps : NULL;
    return ops && ops->pEvaluate == evaluateSummary ? ops : NULL;
}

bool xl6SessionNativeSetOps(xllm_session* writer, XL6SessionOps* ops)
{
    if (!ops) return xllmSessionSetCompactionOps(writer, NULL);
    ops->serialize = ops->table.pSerialize;
    ops->prompt = ops->table.pBuildPrompt;
    ops->evaluate = ops->table.pEvaluate;
    if (ops->serialize) ops->table.pSerialize = serializeCandidates;
    if (ops->prompt) ops->table.pBuildPrompt = buildPrompt;
    ops->table.pEvaluate = evaluateSummary;
    return xllmSessionSetCompactionOps(writer, &ops->table);
}
