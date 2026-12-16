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

/* These three calls can create and finish an internal transaction. When a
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
