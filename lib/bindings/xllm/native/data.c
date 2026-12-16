#include "xlang_xllm_data.h"
#include <string.h>
#include <__xl_runtime/xl6_native_handle.h>

static bool destroyPart(void* raw)
{
    xllmPartUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmPartPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.part", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyPart, .DestroyUnadopted = destroyPart
};

static bool destroyMessage(void* raw)
{
    xllmMessageUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.message", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMessage, .DestroyUnadopted = destroyMessage
};

static bool traceRequest(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const xllm_request* request = raw;
    return !request->pCancel || visit(xrtCancelOwnership(request->pCancel), context);
}

/* Upstream stores only a borrow. Keep an independent XRT reference in the
 * request until replacement or finalization. Never retain the handle access. */
bool xl6XllmRequestSetCancel(xllm_request* request, xvalue* token)
{
    xcancel* next = NULL;
    if (token) {
        XL6_NativeHandleAccessV1 access = {0};
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
        next = xrtCancelRef(access.raw);
        if (!xl6NativeHandleAccessEndV1(&access) || !next) {
            if (next) xrtCancelDestroy(next);
            return false;
        }
    }
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        if (next) xrtCancelDestroy(next);
        return false;
    }
    xcancel* previous = request->pCancel;
    xllmRequestSetCancel(request, next);
    if (previous) xrtCancelDestroy(previous);
    return xrtOwnershipScopeEnd(&mutation);
}

static bool destroyRequest(void* raw)
{
    xllm_request* request = raw;
    if (request->pCancel && !xl6XllmRequestSetCancel(request, NULL)) return false;
    xllmRequestUnit(request);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.request", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceRequest, .Destroy = destroyRequest, .DestroyUnadopted = destroyRequest
};

static bool destroyError(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmErrorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.error", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyError, .DestroyUnadopted = destroyError
};

/* Only mutable profiles reach this policy. Their sId owns one contiguous
 * allocation, with sModel pointing inside it. Built-ins own neither. */
static bool destroyProfile(void* raw)
{
    xllm_model_profile* profile = raw;
    if (profile->sId) xrtFree((void*)profile->sId);
    xrtFree(profile);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmProfilePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.profile", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyProfile, .DestroyUnadopted = destroyProfile
};

void xl6XllmProfileReset(xllm_model_profile* profile)
{
    if (profile->sId) xrtFree((void*)profile->sId);
    xllmModelProfileInit(profile);
}

static bool replaceIdentity(xllm_model_profile* profile, xstrview id, xstrview model)
{
    if (id.Size > SIZE_MAX - 2 || model.Size > SIZE_MAX - 2 - id.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    char* pair = xrtMalloc(id.Size + model.Size + 2);
    if (!pair) {
        xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    if (id.Size) memcpy(pair, id.Data, id.Size);
    pair[id.Size] = 0;
    char* next = pair + id.Size + 1;
    if (model.Size) memcpy(next, model.Data, model.Size);
    next[model.Size] = 0;
    const char* old = profile->sId;
    profile->sId = pair;
    profile->sModel = next;
    if (old) xrtFree((void*)old);
    return true;
}

bool xl6XllmProfileCopyIdentity(xllm_model_profile* profile, xstrview id, xstrview model)
{
    if ((id.Size && (!id.Data || memchr(id.Data, 0, id.Size))) ||
        (model.Size && (!model.Data || memchr(model.Data, 0, model.Size)))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    return replaceIdentity(profile, id, model);
}

/* GetModelProfile seals the client when it succeeds. Its borrowed strings
 * remain tied to the client. Publish an independent record only after both
 * strings have been copied. Failure leaves the caller's record unchanged. */
int xl6XllmClientCopyProfile(const XL6XllmClient* client, xllm_model_profile* output, bool* found)
{
    xllm_model_profile current;
    *found = xllmClientGetModelProfile(client->native, &current);
    if (!*found) return 1;
    if (!replaceIdentity(output, xrtStrView(current.sId), xrtStrView(current.sModel))) return 0;
    current.sId = output->sId;
    current.sModel = output->sModel;
    *output = current;
    return 1;
}

void xl6XllmReleaseClient(XL6XllmClient* client)
{
    if (!client || --client->references) return;
    xllmClientDestroy(client->native);
    xrtFree(client);
}

static bool destroyClient(void* raw)
{
    xl6XllmReleaseClient(raw);
    return true;
}

void xl6XllmReleaseCall(XL6XllmCall* call)
{
    if (!call) return;
    xllmCallDestroy(call->native);
    xl6XllmReleaseClient(call->client);
    xrtFree(call);
}

static bool destroyCall(void* raw)
{
    xl6XllmReleaseCall(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmCallPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.call", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyCall, .DestroyUnadopted = destroyCall
};

int xl6XllmStart(XL6XllmClient* client, const xllm_request* request, const xllm_stream_callbacks* callbacks,
                 XL6XllmCall** output, xllm_error* error)
{
    *output = NULL;
    if (client->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XllmCall* call = xrtMalloc(sizeof(*call));
    if (!call) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    xllm_call* native = xllmClientStart(client->native, request, callbacks, error);
    if (!native) {
        xrtFree(call);
        return 0;
    }
    ++client->references;
    *call = (XL6XllmCall){native, client, false};
    *output = call;
    return 0;
}

const XL6_ForeignViewDescriptorV1 xl6XllmClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.client", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyClient, .DestroyUnadopted = destroyClient
};

static bool destroyClientConfig(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmClientConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyClientConfig, .DestroyUnadopted = destroyClientConfig
};

static bool traceCompletion(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6XllmCompletion* item = raw;
    return !item->transportError || visit(xrtErrorOwnership(item->transportError), context);
}

static bool destroyCompletion(void* raw)
{
    xl6XllmReleaseCompletion(raw);
    return true;
}

static bool beginCompletion(void* raw, void* storage)
{
    ((XL6XllmCompletionCall*)storage)->result = raw;
    return true;
}

static bool endCompletion(void* storage)
{
    ((XL6XllmCompletionCall*)storage)->result = NULL;
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmCompletionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.completion", .watchAlignment = 1,
    .callBytes = sizeof(XL6XllmCompletionCall), .callAlignment = _Alignof(XL6XllmCompletionCall),
    .CallBegin = beginCompletion, .CallEnd = endCompletion,
    .TraceRaw = traceCompletion, .Destroy = destroyCompletion, .DestroyUnadopted = destroyCompletion
};

/* The response is immutable and remains at one address for the lifetime
 * of its completion. The owner invalidates its child on close. */
static bool watchResponse(void* raw, void* storage, void (*invalidate)(void*), void* user)
{
    (void)invalidate;
    (void)user;
    ((XL6XllmResponseWatch*)storage)->response = raw;
    return true;
}

static void unwatchResponse(void* storage)
{
    ((XL6XllmResponseWatch*)storage)->response = NULL;
}

const XL6_ForeignViewDescriptorV1 xl6XllmResponsePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.response", .watchBytes = sizeof(XL6XllmResponseWatch),
    .watchAlignment = _Alignof(XL6XllmResponseWatch), .callAlignment = 1,
    .Watch = watchResponse, .Unwatch = unwatchResponse
};

static bool destroyHistory(void* raw)
{
    xllmHistoryDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmHistoryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.history", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyHistory, .DestroyUnadopted = destroyHistory
};
