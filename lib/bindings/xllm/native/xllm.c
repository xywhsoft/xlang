#include "xlang_xllm.h"

/* A cancelled stream can still have callback references after WAIT_CLOSE.
 * Stop is blocking but rejects a live stream. TryStop keeps a busy private
 * engine running until the last network object retires. As soon as shutdown
 * starts, use the original blocking join. Preserve failures and the original
 * error if the engine is still busy at the end of the grace period. */
static bool xl6XllmStopPrivateEngine(xnetengine* engine)
{
    double deadline = 0;
    for (;;) {
        xnetretireresult result = xrtNetEngineTryStop(engine);
        if (result == XNET_RETIRE_READY) return true;
        if (result == XNET_RETIRE_ERROR) return false;
        if (xrtNetEngineState(engine) != XNET_ENGINE_RUNNING) return xrtNetEngineStop(engine);
        if (!deadline) deadline = xrtTimer() + 5.0;
        if (xrtTimer() >= deadline) return xrtNetEngineStop(engine);
        xrtSleep(1);
    }
}

/* Only xllm__transport_client_unit calls Stop, only for a private engine.
 * The hosted variant has already resolved the original symbols above. */
#undef xrtNetEngineStop
#define xrtNetEngineStop xl6XllmStopPrivateEngine
#define XLLM_IMPLEMENTATION
#include "../vendor/xllm.h"
#undef xrtNetEngineStop

/* The model provider owns the allocator used by xllmResponseDestroy.
 * Never allocate a test reply in the session or application module. */
bool xl6XllmCopyInput(const xllm_request* request, size_t index, xllm_message* output)
{
    if (index >= request->iMessageCount) return false;
    xllm_message next;
    if (!xllm__message_clone(&next, request->pMessages + index)) return false;
    xllmMessageUnit(output);
    *output = next;
    return true;
}

bool xl6XllmReplyCopy(xllm_response** output, const xllm_message* message,
                      const xllm_usage* usage, unsigned int finish)
{
    /* This builder supports the compact assistant representation.
     * Reject input that would silently lose parts or native metadata. */
    if (message->eRole != XLLM_ROLE_ASSISTANT || message->iPartCount ||
        message->sNative || message->sToolCallId ||
        (message->sContent && !xllm__utf8_valid(message->sContent)) ||
        message->iToolCallCount > SIZE_MAX / sizeof(xllm_tool_call)) return false;
    xllm_response* reply = xllm__calloc(1, sizeof(*reply));
    if (!reply) return false;
    if (message->sContent && !(reply->sContent = xllm__strdup(message->sContent))) goto failed;
    if (message->sReasoningContent &&
        !(reply->sReasoningContent = xllm__strdup(message->sReasoningContent))) goto failed;
    if (message->iToolCallCount) {
        /* The final count is known. Only completed clones belong to the
         * response. A failed clone releases its own partial strings. */
        reply->pToolCalls = xllm__malloc(message->iToolCallCount * sizeof(*reply->pToolCalls));
        if (!reply->pToolCalls) goto failed;
        reply->iToolCallCap = message->iToolCallCount;
        for (size_t i = 0; i < message->iToolCallCount; ++i) {
            if (!xllm__tool_call_clone(&reply->pToolCalls[i], &message->pToolCalls[i])) goto failed;
            ++reply->iToolCallCount;
        }
    }
    reply->eFinish = (xllm_finish)finish;
    reply->tUsage = *usage;
    reply->tStats.tUsage = *usage;
    xllmResponseDestroy(*output);
    *output = reply;
    return true;
failed:
    xllmResponseDestroy(reply);
    return false;
}

/* xllmClientSetHooks returns void, including when locking fails. Only
 * the creator thread can install a managed default. Check publication
 * before transferring its single userdata pointer to the new owner. */
bool xl6XllmInstallHooks(xllm_client* client, const xllm_hooks* hooks)
{
    xllmClientSetHooks(client, hooks);
    return hooks ? client->bHasHooks && client->tHooks.pUserData == hooks->pUserData
                 : !client->bHasHooks;
}

const char* xl6XllmHookModel(const xllm_client* client) { return client->sModel; }
unsigned int xl6XllmHookProvider(const xllm_client* client) { return client->eProvider; }

static char* copyHookText(xstrview text)
{
    if (text.Size == SIZE_MAX || (text.Size && (!text.Data || memchr(text.Data, 0, text.Size))))
        return NULL;
    char* next = xllm__malloc(text.Size + 1);
    if (!next) return NULL;
    if (text.Size) memcpy(next, text.Data, text.Size);
    next[text.Size] = 0;
    return next;
}

bool xl6XllmWireCopy(xllm_wire* wire, xstrview text)
{
    char* next = copyHookText(text);
    if (!next) return false;
    if (wire->sBody != ((XL6XllmWire*)wire)->original) xllm__free(wire->sBody);
    wire->sBody = next;
    wire->iBodySize = text.Size;
    if (wire->iBodyCapacity) wire->iBodyCapacity = text.Size + 1;
    return true;
}

static bool replaceHookText(char** output, xstrview text)
{
    char* next = copyHookText(text);
    if (!next) return false;
    if (!xllm__utf8_valid(next)) {
        xllm__free(next);
        return false;
    }
    xllm__free(*output);
    *output = next;
    return true;
}

bool xl6XllmToolIdCopy(xllm_tool_call* value, xstrview text)
{
    return replaceHookText(&value->sId, text);
}

bool xl6XllmToolNameCopy(xllm_tool_call* value, xstrview text)
{
    return replaceHookText(&value->sName, text);
}

bool xl6XllmToolArgsCopy(xllm_tool_call* value, xstrview text)
{
    return replaceHookText(&value->sArgumentsJson, text);
}

bool xl6XllmContentCopy(xllm_response* value, xstrview text)
{
    return replaceHookText(&value->sContent, text);
}

bool xl6XllmReasoningCopy(xllm_response* value, xstrview text)
{
    return replaceHookText(&value->sReasoningContent, text);
}

bool xl6XllmRefusalCopy(xllm_response* value, xstrview text)
{
    return replaceHookText(&value->sRefusal, text);
}
