#ifndef XLANG_XLLM_SESSION_H
#define XLANG_XLLM_SESSION_H

#include "xlang_xllm.h"
#define XLLM_SESSION_MODULE_ALL
#include "../vendor/xllm-session.h"

/* Stable stamps describe one writer. Neither caller-provided prefixes
 * nor text computed by a summary callback is part of its generation. */
const xllm_session_hooks* xl6SessionNativeHooks(const xllm_session* writer);
static inline void xl6SessionCheckPrefix(const xllm_session* writer, xllm_request* request, size_t before)
{
    if (!request->pStablePrefixOwner) return;
    if (!before) {
        const xllm_session_hooks* hooks = xl6SessionNativeHooks(writer);
        if (!hooks || !hooks->pRenderSummary) return;
    }
    request->pStablePrefixOwner = NULL;
    request->uStablePrefixStamp = 0;
    request->iStableMessages = 0;
}

/* These arguments live only for the enclosing synchronous run. Each
 * callback has its own admission, context and failure latch. */
typedef struct XL6SessionRunInput {
    const char* prompt;
    const char* model;
    bool (*list)(void*, xllm_request*);
    void* listData;
    bool (*execute)(void*, const xllm_tool_call*, const xllm_executor_ctx*, xllm_executor_result*);
    void* executeData;
    bool (*guard)(void*, xllm_session*, uint32_t, const xllm_response*, size_t);
    void* guardData;
} XL6SessionRunInput;

xllm_result xl6SessionNativeRun(xllm_session* writer, const XL6SessionRunInput* input,
    const xllm_run_policy* options, xcancel* cancel, xllm_run_summary* summary, xllm_error* issue);

#endif
