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
