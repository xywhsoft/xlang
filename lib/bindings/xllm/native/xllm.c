#include "xlang_xllm.h"

/* Assembly and SSE decoders classify invalid JSON themselves. Leaving
 * their parser diagnostic pending would throw at the language boundary
 * before callers could inspect the model error or recover a draft. */
static inline bool xl6XllmValidJson(const char* caller, xstrview text)
{
    if (strcmp(caller, "xllm__assemble_finalize") &&
        strcmp(caller, "xllm__completions_decode_sse") &&
        strcmp(caller, "xllm__responses_decode_sse") &&
        strcmp(caller, "xllm__anthropic_decode_sse"))
        return xrtJsonValid(text);
    bool clean = !xrtGetError();
    bool valid = xrtJsonValid(text);
    if (!valid && clean) {
        const xerror* error = xrtGetError();
        const char* domain = error ? xrtErrorDomain(error) : NULL;
        if (domain && !strcmp(domain, "xrt.json")) xrtClearError();
    }
    return valid;
}

/* The Responses output index is optional, and a provider error code
 * may be a string or an integer. The strict XRT getters report missing
 * or incompatible values as thread errors, even for these probes. */
static inline bool xl6XllmReadInt(const char* caller, const xvalue* value, int64* result)
{
    if ((!strcmp(caller, "xllm__responses_decode_sse") ||
         !strcmp(caller, "xllm__sse_provider_error")) &&
        (!value || xrtValueType(value) != XVALUE_INT))
        return false;
    return xrtValueGetInt(value, result);
}

static inline bool xl6XllmReadString(const char* caller, const xvalue* value, xstrview* result)
{
    if (!strcmp(caller, "xllm__json_text") && (!value || xrtValueType(value) != XVALUE_STRING))
        return false;
    return xrtValueGetString(value, result);
}

/* These helpers already use the provider host slots when present. */
#undef xrtValueGetInt
#undef xrtValueGetString
#define xrtValueGetInt(...) xl6XllmReadInt(__func__, __VA_ARGS__)
#define xrtValueGetString(...) xl6XllmReadString(__func__, __VA_ARGS__)
#undef xrtJsonValid
#define xrtJsonValid(...) xl6XllmValidJson(__func__, __VA_ARGS__)
#define XLLM_IMPLEMENTATION
#include "../vendor/xllm.h"
#undef xrtJsonValid
#undef xrtValueGetString
#undef xrtValueGetInt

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

/* XLLM releases the body with its own allocator, even on a rejected exchange.
 * Validate both inputs before publishing a single, complete reply. */
bool xl6XllmExchangeReply(xllm_exchange_response* response, unsigned int status, xstrview body, xstrview id)
{
    if (response->sBody || status < 100 || status > 599 || id.Size >= sizeof(response->sRequestId) ||
        (id.Size && (!id.Data || memchr(id.Data, 0, id.Size)))) return false;
    char* copy = copyHookText(body);
    if (!copy) return false;
    if (id.Size) memcpy(response->sRequestId, id.Data, id.Size);
    response->sRequestId[id.Size] = 0;
    response->uHttpStatus = status;
    response->iBodySize = body.Size;
    response->sBody = copy;
    return true;
}

bool xl6XllmExchangeReport(xllm_error* issue, unsigned int code, const char* message)
{
    if (!issue || !message || code == XLLM_ERROR_NONE || code > XLLM_ERROR_OUTPUT_LIMIT ||
        strlen(message) >= sizeof(issue->sMessage)) return false;
    xllm__error_set(issue, (xllm_error_code)code, message);
    return true;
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
