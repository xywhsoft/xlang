#include "xlang_http_service.h"
#include <__xl_runtime/xl6_native_handle.h>
#include "xhttp_service_tls_role.h"
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>

typedef struct ServiceCallbacks {
    XL6HttpServiceHandlers Handlers;
    XL6HttpServiceOwner Owner;
    xvalue* TlsOwner;
} ServiceCallbacks;

typedef struct ServiceStart {
    xhttpserverconfig Config;
    xhttpserverevents Events;
    const xhttpservertlsconfig* Tls;
    xhttpserver* Native;
} ServiceStart;

struct XL6HttpRequestSlot {
    xatomicptr Request;
};

void xl6HttpServiceConfigInit(XL6HttpServiceConfig* output)
{
    xhttpserverconfig config;
    xrtHttpServerConfigInit(&config);
    *output = (XL6HttpServiceConfig){config.Http1, config.WriteSize, config.HeaderTimeout,
        config.BodyTimeout, config.RequestTimeout, config.IdleTimeout, config.WriteTimeout,
        config.MaxConnections, config.MaxInformations};
}

static void releaseCallbacks(ServiceCallbacks* callbacks)
{
    xerror* primary = xrtTakeError();
    (void)callbacks->Owner.Drop(callbacks->Owner.reference.Data);
    if (callbacks->TlsOwner) xrtValueRelease(callbacks->TlsOwner);
    xrtFree(callbacks);
    if (primary) xrtSetErrorTake(primary);
}

static void request(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* value, void* data)
{
    const ServiceCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        callbacks->Handlers.Request(server, connection, value, callbacks->Handlers.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        if (result.ok) return;
        xrtErrorFree(result.error);
    }
    static const uint8 body[] = "Internal Server Error";
    if (xrtHttpConnReply(connection, 500, XRT_STR_LITERAL("text/plain; charset=utf-8"),
                         (xbytesview){body, sizeof(body) - 1}) != XNET_RESULT_OK) {
        /* An already committed response cannot be replaced by a 500. */
        (void)xrtHttpConnAbort(connection);
    }
}

int xl6HttpServiceReplyWithHeaders(xhttpconn* connection, uint16 status, xstrview type,
    xbytesview body, xstrview headers)
{
    if (!headers.Size) return xrtHttpConnReply(connection, status, type, body);
    xhttpreply* reply = xrtHttpReplyCreate(status);
    if (!reply) return XNET_RESULT_ERROR;
    xhttpheaders* fields = xrtHttpReplyEditHeaders(reply);
    int result = XNET_RESULT_ERROR;
    if (fields && xrtHttpHeadersAddBlock(fields, headers, NULL) &&
        xrtHttpReplySetBytes(reply, body, type)) {
        result = xrtHttpConnRespond(connection, reply);
    }
    xerror* error = xrtTakeError();
    xrtHttpReplyDestroy(reply);
    if (error) xrtSetErrorTake(error);
    return result;
}

static void shutdownService(xhttpserver* server, void* data)
{
    ServiceCallbacks* callbacks = data;
    if (callbacks->Handlers.Shutdown) {
        xl6_error_scope scope = {0};
        if (xl6ErrorScopeBegin(&scope)) {
            callbacks->Handlers.Shutdown(server, callbacks->Handlers.Data);
            xl6_error_result result = xl6ErrorScopeEnd(&scope);
            xrtErrorFree(result.error);
        }
    }
    releaseCallbacks(callbacks);
}

static bool startOnEngine(xnetengine* engine, const xtlsclientconfig* tls, void* opaque)
{
    (void)tls;
    ServiceStart* start = opaque;
    start->Native = start->Tls
        ? xrtHttpServerStartTls(engine, &start->Config, start->Tls, &start->Events)
        : xrtHttpServerStart(engine, &start->Config, &start->Events);
    return start->Native != NULL;
}

void xl6HttpServiceDropStartup(xhttpserver* service)
{
    if (!service) return;
    xerror* primary = xrtTakeError();
    (void)xrtHttpServerAbort(service);
    xrtHttpServerDestroy(service);
    xrtSetErrorTake(primary);
}

static bool borrowHandle(xvalue* object, const XL6_NativeHandlePolicyV1* policy, XL6_NativeHandleAccessV1* access)
{
    xvalue* handle = xrtValueObjectGet(object, XRT_STR_LITERAL("handle"));
    return handle && xl6NativeHandleAccessBeginV1(handle, policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static int startService(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config,
    const xhttpservertlsconfig* tls, xvalue* tlsOwner, const XL6HttpServiceHandlers* handlers,
    const XL6HttpServiceOwner* owner, xhttpserver** output)
{
    *output = NULL;
    xvalue* engineHandle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!engineHandle) return -1;

    ServiceStart start = {.Tls = tls};
    xrtHttpServerConfigInit(&start.Config);
    XL6_NativeHandleAccessV1 access = {0};
    if (!borrowHandle(address, xl6NetAddressHandlePolicyV1Get(), &access)) return -1;
    start.Config.Network.Listen.Address = *(const xnetaddr*)access.raw;
    if (!xl6NativeHandleAccessEndV1(&access)) return -1;
    start.Config.Http1 = config->Http1;
    start.Config.WriteSize = config->WriteSize;
    start.Config.HeaderTimeout = config->HeaderTimeout;
    start.Config.BodyTimeout = config->BodyTimeout;
    start.Config.RequestTimeout = config->RequestTimeout;
    start.Config.IdleTimeout = config->IdleTimeout;
    start.Config.WriteTimeout = config->WriteTimeout;
    start.Config.MaxConnections = config->MaxConnections;
    start.Config.MaxInformations = config->MaxInformations;

    ServiceCallbacks* callbacks = xrtMalloc(sizeof(*callbacks));
    if (!callbacks) return -1;
    *callbacks = (ServiceCallbacks){.Handlers = *handlers, .Owner = *owner};
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(callbacks);
        return -1;
    }
    if (tlsOwner) {
        callbacks->TlsOwner = xrtValueRetain(tlsOwner);
        if (!callbacks->TlsOwner) {
            releaseCallbacks(callbacks);
            return -1;
        }
    }
    start.Events = (xhttpserverevents){.Request = request, .Shutdown = shutdownService, .Data = callbacks};
    bool started = xl6ForeignNetClientVisitV1(engineHandle, NULL, startOnEngine, &start);
    if (!start.Native) {
        releaseCallbacks(callbacks);
        return -1;
    }
    if (!started) {
        xl6HttpServiceDropStartup(start.Native);
        return -1;
    }
    *output = start.Native;
    return 0;
}

int xl6HttpServiceStart(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config,
    const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner, xhttpserver** output)
{
    return startService(engine, address, config, NULL, NULL, handlers, owner, output);
}

int xl6HttpServiceStartTls(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config,
    xvalue* context, xvalue* options, const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner,
    xhttpserver** output)
{
    *output = NULL;
    xhttpservertlsconfig tls;
    xrtHttpServerTlsConfigInit(&tls);
    if (options) {
        XL6_NativeHandleAccessV1 stream = {0};
        if (!borrowHandle(options, xl6TlsStreamOptionsHandlePolicyV1Get(), &stream)) return -1;
        tls.Stream = *(const xtlsstreamconfig*)stream.raw;
        if (!xl6NativeHandleAccessEndV1(&stream)) return -1;
    }

    XL6_NativeHandleAccessV1 roleAccess = {0};
    if (!borrowHandle(context, xl6TlsServerContextHandlePolicyV1Get(), &roleAccess)) return -1;
    const XL6_TlsServerContextV1* role = roleAccess.raw;
    tls.Handshake.Context = role->parameters;
    tls.Handshake.Identity = role->identity;
    tls.Handshake.Protocols = role->protocols ? role->protocols->views : NULL;
    tls.Handshake.ProtocolCount = role->protocols ? role->protocols->count : 0;
    tls.Handshake.RequireProtocol = role->requireProtocol;
    if (role->selector.data) {
        tls.Handshake.Select = role->selector.ops->Select;
        tls.Handshake.SelectContext = role->selector.data;
    }
    if (role->resumeLookup.data) {
        tls.Handshake.ResumeOwnedV1 = role->resumeLookup.ops->Lookup;
        tls.Handshake.ResumeContext = role->resumeLookup.data;
        tls.Handshake.ResumeAgeTolerance = role->resumeAgeTolerance;
    }

    /* The native snapshot retains identity and parameters and copies ALPN.
       Only the optional callback userdata requires a lasting role owner. */
    xvalue* tlsOwner = role->selector.data || role->resumeLookup.data ? roleAccess.value : NULL;
    int result = startService(engine, address, config, &tls, tlsOwner, handlers, owner, output);
    xerror* primary = result ? xrtTakeError() : NULL;
    if (!xl6NativeHandleAccessEndV1(&roleAccess) && !result) {
        xl6HttpServiceDropStartup(*output);
        *output = NULL;
        result = -1;
    }
    if (primary) xrtSetErrorTake(primary);
    return result;
}

static bool destroyService(void* raw)
{
    xrtHttpServerDestroy(raw);
    return true;
}

static bool destroyWait(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

int xl6HttpRequestSlotOpen(XL6HttpRequestSlot** output)
{
    *output = xrtMalloc(sizeof(**output));
    if (!*output) return -1;
    xrtAtomicPtrInit(&(*output)->Request, NULL);
    return 0;
}

void xl6HttpRequestSlotDrop(XL6HttpRequestSlot* slot)
{
    xrtHttpServerRequestDestroy(xrtAtomicPtrLoad(&slot->Request, XMEMORY_ACQUIRE));
    xrtFree(slot);
}

int xl6HttpRequestSlotTake(XL6HttpRequestSlot* slot, xhttpserverrequest** output)
{
    *output = xrtAtomicPtrExchange(&slot->Request, NULL, XMEMORY_ACQ_REL);
    return 0;
}

bool xl6HttpRequestRetainInto(const xhttpserverrequest* request, XL6HttpRequestSlot* slot)
{
    if (xrtAtomicPtrLoad(&slot->Request, XMEMORY_ACQUIRE)) return false;
    xhttpserverrequest* kept = xrtHttpServerRequestRef((xhttpserverrequest*)request);
    if (!kept) return false;
    void* empty = NULL;
    if (xrtAtomicPtrCompareExchange(&slot->Request, &empty, kept, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return true;
    xrtHttpServerRequestDestroy(kept);
    return false;
}

static bool destroyRequestSlot(void* raw)
{
    xl6HttpRequestSlotDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpServicePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.service", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyService
};
const XL6_ForeignViewDescriptorV1 xl6HttpServiceWaitPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.wait", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyWait
};
const XL6_ForeignViewDescriptorV1 xl6HttpRequestSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.request-slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRequestSlot, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
