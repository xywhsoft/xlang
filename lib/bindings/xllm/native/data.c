#include "xlang_xllm_data.h"
#include <string.h>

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

static bool destroyRequest(void* raw)
{
    xllmRequestUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.request", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRequest, .DestroyUnadopted = destroyRequest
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
int xl6XllmClientCopyProfile(const xllm_client* client, xllm_model_profile* output, bool* found)
{
    xllm_model_profile current;
    *found = xllmClientGetModelProfile(client, &current);
    if (!*found) return 1;
    if (!replaceIdentity(output, xrtStrView(current.sId), xrtStrView(current.sModel))) return 0;
    current.sId = output->sId;
    current.sModel = output->sModel;
    *output = current;
    return 1;
}

static bool destroyClient(void* raw)
{
    xllmClientDestroy(raw);
    return true;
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
    .Destroy = destroyCompletion, .DestroyUnadopted = destroyCompletion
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
