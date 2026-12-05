#include "xlang_http_client_api.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>

int xl6XhttpClientOpen(xvalue* engine, const XL6XhttpClientConfig* config, xhttpclient** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;

    XL6_ExecutionScopeV1 scope = {0};
    if (xl6ExecutionResourceEnterV1(access.raw, true, &scope)) {
        xhttpclientconfig native;
        if (config) {
            xrtHttpClientConfigInit(&native);
            native.Call = config->Stream;
            native.Exchange = config->Exchange;
            native.Timeout = config->Timeout;
            native.IdleTimeout = config->IdleTimeout;
            native.Redirect = config->Redirect;
            native.Pool = config->Pool;
        }
        *output = xrtHttpClientCreate(scope.engine, config ? &native : NULL);
        xl6ExecutionResourceLeaveV1(&scope);
    }
    if (!xl6NativeHandleAccessEndV1(&access)) {
        xrtHttpClientDestroy(*output);
        *output = NULL;
    }
    return *output ? 0 : -1;
}

static bool dropClient(void* raw)
{
    xrtHttpClientDestroy(raw);
    return true;
}

static bool dropResult(void* raw)
{
    xrtHttpResultDestroy(raw);
    return true;
}

static bool dropFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.client", .watchAlignment = 1, .callAlignment = 1, .Destroy = dropClient
};
const XL6_ForeignViewDescriptorV1 xl6XhttpClientResultPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.result", .watchAlignment = 1, .callAlignment = 1, .Destroy = dropResult
};
const XL6_ForeignViewDescriptorV1 xl6XhttpClientFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.future", .watchAlignment = 1, .callAlignment = 1, .Destroy = dropFuture
};
const XL6_ForeignViewDescriptorV1 xl6XhttpClientShutdownPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.shutdown", .watchAlignment = 1, .callAlignment = 1, .Destroy = dropFuture
};
