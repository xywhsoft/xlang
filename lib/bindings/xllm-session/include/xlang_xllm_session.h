#ifndef XLANG_XLLM_SESSION_H
#define XLANG_XLLM_SESSION_H

#include "xlang_xllm.h"
#define XLLM_SESSION_MODULE_ALL
#include "../vendor/xllm-session.h"
#include <string.h>

/* Copy only complete names. No terminator and no pointer into a provider
 * survives this call, even when the caller reuses a larger output span. */
static inline size_t xl6SessionStateNameInto(xllm_session_state state, void* output, size_t capacity)
{
    const char* name = xllmSessionStateName(state);
    size_t required = strlen(name);
    if (output && required <= capacity) memcpy(output, name, required);
    return required;
}

const xllm_session_hooks* xl6SessionNativeHooks(const xllm_session* writer);
bool xl6SessionWorkerActive(const xllm_session* writer);
bool xl6SessionBeginWorker(xllm_session* writer);
void xl6SessionEndWorker(xllm_session* writer);

/* Stage-specific callbacks have one shared userdata argument. Keep
 * direct entries except for the two fallible owning text outputs and
 * the quality record, which can arrive as uninitialized stack storage. */
typedef char* XL6SessionText;
typedef struct XL6SessionOps {
    xllm_compaction_ops table;
    bool (*serialize)(xllm_session*, uint64_t, uint64_t, char**, void*);
    bool (*prompt)(xllm_session*, const char*, const char*, char**, void*);
    bool (*evaluate)(xllm_session*, const char*, xllm_compaction_quality*, void*);
} XL6SessionOps;

const xllm_compaction_ops* xl6SessionNativeOps(const xllm_session* writer);
bool xl6SessionNativeSetOps(xllm_session* writer, XL6SessionOps* ops);
bool xl6SessionOutputCopy(char** output, xstrview text);

typedef struct XL6SessionCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6SessionCallbackOwner;

#endif
