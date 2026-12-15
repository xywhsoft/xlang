#include "xlang_xllm_data.h"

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
