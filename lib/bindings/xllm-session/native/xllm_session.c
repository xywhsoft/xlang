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

const uint64_t* xl6SessionRenderGeneration(const xllm_session* writer, const uint64_t** turn,
                                            const size_t** entries)
{
    *entries = &writer->iEntryCount;
    *turn = &writer->uCurrentTurn;
    return &writer->uRenderGeneration;
}

/* Worker access is exclusive. Only a writer without language callbacks
 * may be lent. The inert table lives in the provider, even for modules.
 * Its identity is stable until join or rollback of a failed start. */
static const xllm_session_hooks workerHooks = {0};

bool xl6SessionWorkerActive(const xllm_session* writer)
{
    return writer && writer->pHooks == &workerHooks;
}

bool xl6SessionBeginWorker(xllm_session* writer)
{
    return writer && !writer->pHooks && !writer->pOps &&
           xllmSessionSetHooks(writer, &workerHooks);
}

void xl6SessionEndWorker(xllm_session* writer)
{
    /* Public SetHooks may refuse changes when recovery is required. */
    if (xl6SessionWorkerActive(writer)) writer->pHooks = NULL;
}

const xllm_session_hooks* xl6SessionNativeHooks(const xllm_session* writer)
{
    return writer && !xl6SessionWorkerActive(writer) ? writer->pHooks : NULL;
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
 * output. Release partial outputs in this provider. */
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
