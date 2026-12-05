#include "xlang_xhttp_sse_client.h"
#include "client_handles.h"
#include <__xl_runtime/xl_foreign_error.h>

struct XL6XhttpSseSession {
    xhttpsseclient* Native;
    volatile int32 References;
    volatile int32 Dispatch;
    xatomic32 Finished;
    XL6XhttpSseHandlers Handlers;
    XL6XhttpSseCallbackOwner Owner;
};

static void releaseSession(XL6XhttpSseSession* session)
{
    if (xrtRefRelease(&session->References) == 0) xrtFree(session);
}

/* The activity reference lasts through Close and the tail of any reentrant callback. */
static void releaseDispatch(XL6XhttpSseSession* session)
{
    if (xrtRefRelease(&session->Dispatch) != 0) return;
    xerror* error = xrtTakeError();
    (void)session->Owner.Drop(session->Owner.reference.Data);
    releaseSession(session);
    if (error) xrtSetErrorTake(error);
}

static bool finish(XL6XhttpSseSession* session)
{
    uint32 expected = 0;
    return xrtAtomic32CompareExchange(&session->Finished, &expected, 1,
        XMEMORY_ACQ_REL, XMEMORY_ACQUIRE);
}

/* Give XRT the original language error for its SSE terminal cause. */
static bool finishDecision(XL6XhttpSseSession* session, xl6_error_scope* scope, bool accepted)
{
    xl6_error_result outcome = xl6ErrorScopeEnd(scope);
    if (!outcome.ok) xrtSetErrorTake(outcome.error);
    releaseDispatch(session);
    return accepted && outcome.ok;
}

static bool onOpen(xhttpsseclient* native, const xhttpresponse* response, void* data)
{
    XL6XhttpSseSession* session = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&session->Dispatch);
    bool ok = session->Handlers.Open(native, response, session->Handlers.Data);
    return finishDecision(session, &scope, ok);
}

static bool onMessage(xhttpsseclient* native, const xhttpssemessage* message, void* data)
{
    XL6XhttpSseSession* session = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&session->Dispatch);
    bool ok = session->Handlers.Message(native, message, session->Handlers.Data);
    return finishDecision(session, &scope, ok);
}

static bool onComment(xhttpsseclient* native, xstrview comment, void* data)
{
    XL6XhttpSseSession* session = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&session->Dispatch);
    bool ok = session->Handlers.Comment(native, &comment, session->Handlers.Data);
    return finishDecision(session, &scope, ok);
}

static bool onRetry(xhttpsseclient* native, uint64 retry, void* data)
{
    XL6XhttpSseSession* session = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&session->Dispatch);
    bool ok = session->Handlers.Retry(native, retry, session->Handlers.Data);
    return finishDecision(session, &scope, ok);
}

static void onRetrying(xhttpsseclient* native, size_t reconnect, uint64 delay, const xerror* error, void* data)
{
    XL6XhttpSseSession* session = data;
    xrtRefRetain(&session->Dispatch);
    session->Handlers.Retrying(native, reconnect, delay, error, session->Handlers.Data);
    releaseDispatch(session);
}

static void onClose(xhttpsseclient* native, xhttpsseclosereason reason, const xerror* error, void* data)
{
    XL6XhttpSseSession* session = data;
    if (!finish(session)) return;
    if (session->Handlers.Close) session->Handlers.Close(native, reason, error, session->Handlers.Data);
    releaseDispatch(session);
}

static int startSession(xhttpclient* http, xstrview url, const xhttprequest* request,
    const xhttpsseclientconfig* config, const XL6XhttpSseHandlers* handlers,
    const XL6XhttpSseCallbackOwner* owner, XL6XhttpSseSession** output)
{
    *output = NULL;
    if (!handlers->Message) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xlang.xhttp-client.sse", XHTTP_SSE_CLIENT_ERROR_ARGUMENT,
            "SSE requires a message callback");
        return -1;
    }
    XL6XhttpSseSession* session = xrtMalloc(sizeof(*session));
    if (!session) return -1;
    session->Native = NULL;
    session->References = 2;
    session->Dispatch = 1;
    session->Handlers = *handlers;
    session->Owner = *owner;
    xrtAtomic32Init(&session->Finished, 0);
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(session);
        return -1;
    }

    xhttpsseclientevents events = {
        .Open = handlers->Open ? onOpen : NULL,
        .Message = onMessage,
        .Comment = handlers->Comment ? onComment : NULL,
        .Retry = handlers->Retry ? onRetry : NULL,
        .Retrying = handlers->Retrying ? onRetrying : NULL,
        .Close = onClose,
        .Data = session
    };
    session->Native = request ? xrtHttpSseConnectRequest(http, request, config, &events) :
        xrtHttpSseConnect(http, url, config, &events);
    if (!session->Native) {
        if (finish(session)) releaseDispatch(session);
        releaseSession(session);
        return -1;
    }
    *output = session;
    return 0;
}

static int connectSse(xhttpclient* http, xstrview url, const xhttprequest* request,
    const XL6XhttpSseConfig* config, const XL6XhttpSseHandlers* handlers,
    const XL6XhttpSseCallbackOwner* owner, xbytesview cookiePartition, xbytesview cachePartition,
    xvalue* proxy, xvalue* cancel, XL6XhttpSseSession** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 proxyAccess = {0}, cancelAccess = {0};
    if (!xl6XhttpBorrowOptional(proxy, xl6NetProxyHandlePolicyV1Get(), &proxyAccess)) return -1;
    int status = -1;
    if (xl6XhttpBorrowOptional(cancel, xl6CancellationTokenHandlePolicyV1Get(), &cancelAccess)) {
        xhttpsseclientconfig native = {
            .Parser = config->Parser, .MaxReconnects = config->MaxReconnects,
            .RetryMin = config->RetryMin, .RetryMax = config->RetryMax
        };
        xl6XhttpCallNativeOptions(&config->Http, (xstrview){0}, &native.Http);
        native.Http.Cookies.PartitionKey = (xstrview){(const char*)cookiePartition.Data, cookiePartition.Size};
        native.Http.Cache.PartitionKey = (xstrview){(const char*)cachePartition.Data, cachePartition.Size};
        native.Http.Proxy.Proxy = proxyAccess.raw;
        native.Http.Cancel = cancelAccess.raw;
        status = startSession(http, url, request, &native, handlers, owner, output);
    }
    xerror* primary = status ? xrtTakeError() : NULL;
    if (!xl6XhttpReleaseOptional(&cancelAccess)) status = -1;
    if (!xl6XhttpReleaseOptional(&proxyAccess)) status = -1;
    if (status && *output) {
        primary = xrtTakeError();
        (void)xl6XhttpSseStop(*output);
        xl6XhttpSseDrop(*output);
        *output = NULL;
    }
    if (primary) xrtSetErrorTake(primary);
    return status;
}

int xl6XhttpSseConnect(xhttpclient* http, xstrview url, const XL6XhttpSseConfig* config,
    xvalue* proxy, xvalue* cancel,
    const XL6XhttpSseHandlers* handlers, const XL6XhttpSseCallbackOwner* owner,
    xbytesview cookiePartition, xbytesview cachePartition, XL6XhttpSseSession** output)
{
    return connectSse(http, url, NULL, config, handlers, owner, cookiePartition, cachePartition, proxy, cancel, output);
}

int xl6XhttpSseConnectRequest(xhttpclient* http, const xhttprequest* request, const XL6XhttpSseConfig* config,
    xvalue* proxy, xvalue* cancel,
    const XL6XhttpSseHandlers* handlers, const XL6XhttpSseCallbackOwner* owner,
    xbytesview cookiePartition, xbytesview cachePartition, XL6XhttpSseSession** output)
{
    return connectSse(http, (xstrview){0}, request, config, handlers, owner, cookiePartition, cachePartition, proxy, cancel, output);
}

void xl6XhttpSseDrop(XL6XhttpSseSession* session)
{
    if (!session) return;
    xrtHttpSseClientDestroy(session->Native);
    releaseSession(session);
}

int xl6XhttpSseRetain(XL6XhttpSseSession* session, XL6XhttpSseSession** output)
{
    *output = NULL;
    if (!xrtHttpSseClientRef(session->Native)) return -1;
    xrtRefRetain(&session->References);
    *output = session;
    return 0;
}

bool xl6XhttpSseStop(XL6XhttpSseSession* session)
{
    return xrtHttpSseClientClose(session->Native);
}

bool xl6XhttpSseResume(XL6XhttpSseSession* session)
{
    return xrtHttpSseClientResume(session->Native);
}

uint32 xl6XhttpSseState(const XL6XhttpSseSession* session)
{
    return xrtHttpSseClientState(session->Native);
}

bool xl6XhttpSsePaused(const XL6XhttpSseSession* session)
{
    return xrtHttpSseClientPaused(session->Native);
}

int xl6XhttpSseInfo(const XL6XhttpSseSession* session, xhttpsseclientinfo* output)
{
    return xl6XhttpSseControlInfo(session->Native, output);
}

bool xl6XhttpSseRaiseCause(const XL6XhttpSseSession* session)
{
    if (!xrtAtomic32Load(&session->Finished, XMEMORY_ACQUIRE)) return true;
    return xl6XhttpSseCallbackRaiseCause(xrtHttpSseClientError(session->Native));
}

static bool destroySession(void* raw)
{
    xl6XhttpSseDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpSseSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.sse-session", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroySession
};
