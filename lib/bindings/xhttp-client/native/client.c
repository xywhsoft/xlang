#include "xlang_http_client_api.h"
#include "client_handles.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <xl_foreign_net.h>
#include <string.h>

typedef struct ClientOpen {
    const XL6XhttpClientConfig* Config;
    xnetresolver* Resolver;
    const xnetproxy* Proxy;
    xcookiejar* Cookies;
    xhttpcache* Cache;
    xhttpclient** Output;
    bool TlsFactory;
} ClientOpen;

static bool openNative(xnetengine* engine, const xtlsclientconfig* tls, void* opaque)
{
    ClientOpen* open = opaque;
    if (tls && (tls->Resume || tls->ResumeOnly || tls->ResumeLimit != XTLS_CLIENT_RESUME_LIMIT_DEFAULT ||
            (tls->ProtocolCount && (tls->ProtocolCount != 1 || tls->Protocols[0].Size != 8 ||
                memcmp(tls->Protocols[0].Data, "http/1.1", 8))))) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xlang.xhttp-client", XHTTP_CLIENT_ERROR_CONFIG,
            "HTTP/1 uses its own ticket cache and the http/1.1 ALPN protocol");
        return false;
    }
    if (open->TlsFactory) {
        *open->Output = xrtHttpClientCreateTls(engine, tls ? tls->Context : NULL, tls ? tls->Verifier : NULL);
        return *open->Output != NULL;
    }
    if (!open->Config) {
        *open->Output = xrtHttpClientCreate(engine, NULL);
        return *open->Output != NULL;
    }
    const XL6XhttpClientConfig* config = open->Config;
    xhttpclientconfig native;
    xrtHttpClientConfigInit(&native);
    native.Call = config->Stream;
    native.Exchange = config->Exchange;
    native.Timeout = config->Timeout;
    native.IdleTimeout = config->IdleTimeout;
    native.Redirect = config->Redirect;
    native.Retry = config->Retry;
    native.Pool = config->Pool;
    native.TlsStream = config->TlsStream;
    native.Resume = config->Resume;
    native.Decompress = config->Decompress;
    native.Cache = (xhttpclientcacheconfig){open->Cache, config->Cache.MaxBody, config->Cache.HeuristicMax,
        config->Cache.MaxRanges, config->Cache.HeuristicPercent, config->Cache.Shared,
        config->Cache.Heuristic, config->Cache.Strict};
    native.SystemTrust = config->SystemTrust;
    native.Proxy = open->Proxy;
    native.Cookies = open->Cookies;
    if (tls) {
        native.TlsContext = tls->Context;
        native.TlsVerifier = tls->Verifier;
    }
    if (open->Resolver && xrtNetEngineCurrent(engine)) {
        xrtSetErrorInfo(XERR_STATE, "xlang.xhttp-client", XHTTP_CLIENT_ERROR_CONFIG,
            "a worker cannot wait for its own HTTP shutdown");
        return false;
    }
    *open->Output = open->Resolver ? xrtHttpClientCreateWithResolver(engine, open->Resolver, &native)
                                   : xrtHttpClientCreate(engine, &native);
    return *open->Output != NULL;
}

static int createClient(xvalue* engine, xvalue* context, xvalue* proxy, ClientOpen* open)
{
    xhttpclient** output = open->Output;
    *output = NULL;
    const xstrview key = XRT_STR_LITERAL("handle");
    xvalue* engineHandle = xrtValueObjectGet(engine, key);
    if (!engineHandle) return -1;
    xvalue* contextHandle = NULL;
    if (context && xrtValueType(context) != XVALUE_NULL) {
        contextHandle = xrtValueObjectGet(context, key);
        if (!contextHandle) return -1;
    }
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XhttpBorrowOptional(proxy, xl6NetProxyHandlePolicyV1Get(), &access)) return -1;
    open->Proxy = access.raw;
    bool opened = xl6ForeignNetClientVisitV1(engineHandle, contextHandle, openNative, open);
    if (!xl6XhttpReleaseOptional(&access)) opened = false;
    if (!opened && *output) {
        xerror* error = xrtTakeError();
        xrtHttpClientDestroy(*output);
        *output = NULL;
        if (error) xrtSetErrorTake(error);
    }
    return opened ? 0 : -1;
}

int xl6XhttpClientOpen(xvalue* engine, const XL6XhttpClientConfig* config, xhttpclient** output)
{
    ClientOpen open = {.Config = config, .Output = output};
    return createClient(engine, NULL, NULL, &open);
}

int xl6XhttpClientOpenTls(xvalue* engine, xvalue* context, xhttpclient** output)
{
    ClientOpen open = {.Output = output, .TlsFactory = true};
    return createClient(engine, context, NULL, &open);
}

int xl6XhttpClientOpenConfigured(xvalue* engine, const XL6XhttpClientConfig* config,
    xvalue* context, xvalue* proxy, xcookiejar* cookies, xhttpcache* cache, xhttpclient** output)
{
    ClientOpen open = {.Config = config, .Cookies = cookies, .Cache = cache, .Output = output};
    return createClient(engine, context, proxy, &open);
}

/* The resolver scope is thread-affine. No owner of the temporary client
 * escapes. Establish the completion fence before permitting submissions. */
bool xl6XhttpWithResolverContext(xvalue* engine, xvalue* resolver, const XL6XhttpClientConfig* config,
    xvalue* context, XL6XhttpResolverVisit visit, void* data)
{
    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 scope = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(resolver, XRT_STR_LITERAL("handle")),
            xl6NetResolverHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    xhttpclient* client = NULL;
    bool ok = false;
    if (entered && scope.resolver) {
        ClientOpen open = {.Config = config, .Resolver = scope.resolver, .Output = &client};
        if (createClient(engine, context, NULL, &open) == 0) {
            xfuture* closed = xrtHttpClientWaitAsync(client);
            if (closed) ok = visit(client, data);
            xerror* cause = xrtTakeError();
            /* A visitor may have submitted requests or thrown before waiting.
             * Stop all work, including the idle pool, before ending the loan. */
            (void)xrtHttpClientAbort(client);
            if (closed && xrtFutureWait(closed) != XWAIT_OK) {
                /* A failed wait cannot shorten the physical resolver loan. */
                ok = false;
                if (!cause) cause = xrtTakeError();
                while (xrtHttpClientState(client) != XHTTP_CLIENT_CLOSED) xrtSleep(1);
            }
            xrtFutureDestroy(closed);
            xrtHttpClientDestroy(client);
            if (cause) xrtSetErrorTake(cause);
        }
    }
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return ok;
}

static void abandonFuture(xfuture* future)
{
    (void)xrtFutureCancel(future);
    xrtFutureDestroy(future);
}

#define XL6_XHTTP_CLIENT_DO(Name, Result, Drop) \
int xl6XhttpClientDo##Name(xhttpclient* client, const xhttprequest* request, \
    const XL6XhttpCallOptions* options, xvalue* proxy, xstrview customTarget, \
    xbytesview cookiePartition, xbytesview cachePartition, Result** output) \
{ \
    *output = NULL; \
    xhttpcalloptions native; \
    XL6XhttpCallOptions defaults; \
    if (!options) { \
        xl6XhttpCallOptionsInit(&defaults); \
        options = &defaults; \
    } \
    xl6XhttpCallNativeOptions(options, customTarget, &native); \
    native.Cookies.PartitionKey = (xstrview){(const char*)cookiePartition.Data, cookiePartition.Size}; \
    native.Cache.PartitionKey = (xstrview){(const char*)cachePartition.Data, cachePartition.Size}; \
    XL6_NativeHandleAccessV1 access = {0}; \
    if (!xl6XhttpBorrowOptional(proxy, xl6NetProxyHandlePolicyV1Get(), &access)) return -1; \
    native.Proxy.Proxy = access.raw; \
    *output = xrtHttpClientDo##Name(client, request, &native); \
    if (!xl6XhttpReleaseOptional(&access) && *output) { \
        xerror* error = xrtTakeError(); \
        Drop(*output); \
        if (error) xrtSetErrorTake(error); \
        *output = NULL; \
    } \
    return *output ? 0 : -1; \
}
XL6_XHTTP_CLIENT_DO(Async, xfuture, abandonFuture)
XL6_XHTTP_CLIENT_DO(Sync, xhttpresult, xrtHttpResultDestroy)
#undef XL6_XHTTP_CLIENT_DO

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
