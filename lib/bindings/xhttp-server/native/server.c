#include "xlang_http_mux.h"
#include "xlang_http_static.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_callback_failure.h>
#include "xhttp_service_tls_role.h"
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>
#include <__xl_runtime/xl6_foreign_resource.h>

typedef struct ServiceCallbacks {
    XL6HttpServiceHandlers Handlers;
    XL6HttpServiceOwner Owner;
    xvalue* TlsOwner;
} ServiceCallbacks;

struct XL6HttpEventSet {
    XL6HttpEventHandlers Handlers;
    XL6HttpServiceOwner Owner;
};

/* Request-only service instances retain their compact callback storage. */
typedef struct ServiceEvents {
    ServiceCallbacks Base;
    XL6HttpHeadersProc Headers;
    XL6HttpBodyProc Body;
    XL6HttpNoticeProc Notice;
} ServiceEvents;

typedef struct ServiceStart {
    xhttpserverconfig Config;
    xhttpserverevents Events;
    const xhttpservertlsconfig* Tls;
    xhttpserverrouter* Router;
    xhttpservermux* Mux;
    xhttpserver* Native;
} ServiceStart;

typedef struct RouteCallback {
    XL6HttpRouteHandler Handler;
    void* Data;
    XL6HttpServiceOwner Owner;
} RouteCallback;

/* A request-only route keeps its original allocation and dispatch. */
typedef struct RouteEvents {
    RouteCallback Request;
    XL6HttpRouteHeaders Headers;
    XL6HttpRouteBody Body;
    void (*Release)(void*);
} RouteEvents;

struct XL6HttpRequestSlot {
    xatomicptr Request;
};

void xl6HttpServiceConfigInit(XL6HttpServiceConfig* output)
{
    xhttpserverconfig config;
    xrtHttpServerConfigInit(&config);
    const xnetlistenconfig* listen = &config.Network.Listen;
    *output = (XL6HttpServiceConfig){config.Http1, config.WriteSize, config.HeaderTimeout,
        config.BodyTimeout, config.RequestTimeout, config.IdleTimeout, config.WriteTimeout,
        config.MaxConnections, config.MaxInformations, config.Network.AcceptQueueLimit,
        config.Network.SharedPort, config.Network.Mode == XNET_SERVER_REUSE_PORT,
        {listen->Stream, listen->Affinity, listen->AcceptConcurrency, listen->AcceptQueueLimit,
         listen->Backlog, listen->Distribution, listen->ReuseAddress, listen->ReusePort,
         listen->ExclusiveAddress, listen->IPv6Only}};
}

static void releaseCallbacks(ServiceCallbacks* callbacks)
{
    xerror* primary = xrtTakeError();
    (void)callbacks->Owner.Drop(callbacks->Owner.reference.Data);
    if (callbacks->TlsOwner) xrtValueRelease(callbacks->TlsOwner);
    xrtFree(callbacks);
    if (primary) xrtSetErrorTake(primary);
}

static void failedRequest(xhttpconn* connection)
{
    static const uint8 body[] = "Internal Server Error";
    if (xrtHttpConnReply(connection, 500, XRT_STR_LITERAL("text/plain; charset=utf-8"),
                         (xbytesview){body, sizeof(body) - 1}) != XNET_RESULT_OK) {
        /* An already committed response cannot be replaced by a 500. */
        (void)xrtHttpConnAbort(connection);
    }
}

static void request(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* value, void* data)
{
    const ServiceCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        callbacks->Handlers.Request(server, connection, value, callbacks->Handlers.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
}

static xhttpserverbodypolicy serviceHeaders(xhttpserver* server, xhttpconn* connection,
    const xhttpserverrequest* value, void* data)
{
    const ServiceEvents* events = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        uint32 policy = events->Headers(server, connection, value, events->Base.Handlers.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return (xhttpserverbodypolicy)policy;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
    return XHTTP_SERVER_BODY_REJECT;
}

static bool serviceBody(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* value,
    xbytesview bytes, void* data)
{
    const ServiceEvents* events = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        bool accepted = events->Body(server, connection, value, &bytes, events->Base.Handlers.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return accepted;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
    return false;
}

bool xl6HttpNoticeError(XL6HttpNotice* notice)
{
    if (notice->Error) xrtSetError(notice->Error);
    else if (notice->Result != XNET_RESULT_OK) xrtSetErrorKind(XERR_IO);
    else return true;
    return false;
}

/* Error can also be raised by the listener without a connection. Observer
 * failures cannot replace the original error or an already committed reply. */
static void notifyService(xhttpserver* server, xhttpconn* connection, int kind, int status,
    const xerror* error, ServiceEvents* events)
{
    XL6HttpNotice notice = {connection, error, kind, status};
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        events->Notice(server, &notice, events->Base.Handlers.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        if (connection) xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        xrtErrorFree(result.error);
    }
}

static void serviceOpen(xhttpserver* server, xhttpconn* connection, void* data)
{
    notifyService(server, connection, HTTP_SERVICE_OPEN, XNET_RESULT_OK, NULL, data);
}

static void serviceClose(xhttpserver* server, xhttpconn* connection, xnetresult status,
    const xerror* error, void* data)
{
    notifyService(server, connection, HTTP_SERVICE_CLOSE, status, error, data);
}

static void serviceError(xhttpserver* server, xhttpconn* connection, const xerror* error, void* data)
{
    notifyService(server, connection, HTTP_SERVICE_ERROR, XNET_RESULT_ERROR, error, data);
}

static void routedRequest(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* value,
    const xhttprouteparam* params, size_t count, void* data)
{
    const RouteCallback* route = data;
    const XL6HttpRouteParams captures = {params, count};
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        route->Handler(server, connection, value, &captures, route->Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
}

static xhttpserverbodypolicy routedHeaders(xhttpserver* server, xhttpconn* connection,
    const xhttpserverrequest* request, const xhttprouteparam* params, size_t count, void* data)
{
    const RouteEvents* route = data;
    const XL6HttpRouteParams captures = {params, count};
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        uint32 policy = route->Headers(server, connection, request, &captures, route->Request.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return (xhttpserverbodypolicy)policy;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
    return XHTTP_SERVER_BODY_REJECT;
}

static bool routedBody(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* request,
    const xhttprouteparam* params, size_t count, xbytesview bytes, void* data)
{
    const RouteEvents* route = data;
    const XL6HttpRouteParams captures = {params, count};
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        bool accepted = route->Body(server, connection, request, &captures, &bytes, route->Request.Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
        if (result.ok) return accepted;
        xrtErrorFree(result.error);
    }
    failedRequest(connection);
    return false;
}

static void releaseRoute(void* data)
{
    RouteCallback* route = data;
    xerror* primary = xrtTakeError();
    (void)route->Owner.Drop(route->Owner.reference.Data);
    xrtFree(route);
    if (primary) xrtSetErrorTake(primary);
}

static void releaseRouteEvents(void* data)
{
    RouteEvents* route = data;
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        route->Release(route->Request.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else {
        result = (xl6_error_result){false, xrtTakeError()};
    }
    releaseRoute(data);
    if (!result.ok) xl6CallbackFailureRecordV1(result);
}

static bool registerRoute(xhttpserverrouter* router, xstrview method, xstrview pattern,
    const XL6HttpRouteHandlers* handlers, const XL6HttpServiceOwner* owner)
{
    bool extended = handlers->Headers || handlers->Body || handlers->Release;
    RouteCallback* route = xrtMalloc(extended ? sizeof(RouteEvents) : sizeof(RouteCallback));
    if (!route) return false;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(route);
        return false;
    }
    *route = (RouteCallback){handlers->Request, handlers->Data, *owner};
    xhttpserverrouteevents events;
    xrtHttpServerRouteEventsInit(&events);
    if (extended) {
        RouteEvents* all = (RouteEvents*)route;
        all->Headers = handlers->Headers;
        all->Body = handlers->Body;
        all->Release = handlers->Release;
        events.Headers = all->Headers ? routedHeaders : NULL;
        events.Body = all->Body ? routedBody : NULL;
    }
    events.Request = routedRequest;
    events.Release = handlers->Release ? releaseRouteEvents : releaseRoute;
    events.Data = route;
    if (xrtHttpServerRouteEvents(router, method, pattern, &events)) return true;
    /* XRT accepts the application Release obligation only on success. */
    releaseRoute(route);
    return false;
}

bool xl6HttpServerRoute(xhttpserverrouter* router, xstrview method, xstrview pattern, XL6HttpRouteHandler handler,
    void* data, const XL6HttpServiceOwner* owner)
{
    const XL6HttpRouteHandlers handlers = {.Request = handler, .Data = data};
    return registerRoute(router, method, pattern, &handlers, owner);
}

bool xl6HttpServerRouteEvents(xhttpserverrouter* router, xstrview method, xstrview pattern,
    const XL6HttpRouteHandlers* handlers, const XL6HttpServiceOwner* owner)
{
    return registerRoute(router, method, pattern, handlers, owner);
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
    if (start->Mux) {
        const xhttpserverevents* events = start->Events.Shutdown ? &start->Events : NULL;
        start->Native = start->Tls
            ? xrtHttpServerMuxStartTls(engine, &start->Config, start->Tls, start->Mux, events)
            : xrtHttpServerMuxStart(engine, &start->Config, start->Mux, events);
        return start->Native != NULL;
    }
    if (start->Router) {
        /* A null fallback keeps XRT's own 404, 405 and OPTIONS handling. */
        start->Native = start->Tls
            ? xrtHttpServerRouterStartTls(engine, &start->Config, start->Tls, start->Router,
                start->Events.Shutdown ? &start->Events : NULL)
            : xrtHttpServerRouterStart(engine, &start->Config, start->Router,
                start->Events.Shutdown ? &start->Events : NULL);
        return start->Native != NULL;
    }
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

static void configureListen(xnetlistenconfig* listen, const XL6HttpListenConfig* config)
{
    listen->Stream = config->Stream;
    listen->Affinity = config->Affinity;
    listen->AcceptConcurrency = config->AcceptConcurrency;
    listen->AcceptQueueLimit = config->AcceptQueueLimit;
    listen->Backlog = config->Backlog;
    listen->Distribution = config->Distribution;
    listen->ReuseAddress = config->ReuseAddress;
    listen->ReusePort = config->ReusePort;
    listen->ExclusiveAddress = config->ExclusiveAddress;
    listen->IPv6Only = config->IPv6Only;
}

/* Small lists keep the endpoint snapshots in the handle itself. No address
 * or configuration supplied by the application escapes add(). */
struct XL6HttpListenerList {
    size_t count, capacity;
    xnetlistenconfig* entries;
    xnetlistenconfig local[4];
};

int xl6HttpListenerListOpen(XL6HttpListenerList** output)
{
    XL6HttpListenerList* list = xrtCalloc(1, sizeof(*list));
    *output = list;
    if (!list) return -1;
    list->entries = list->local;
    list->capacity = sizeof(list->local) / sizeof(*list->local);
    return 0;
}

void xl6HttpListenerListDrop(XL6HttpListenerList* list)
{
    if (!list) return;
    if (list->entries != list->local) xrtFree(list->entries);
    xrtFree(list);
}

static bool destroyListenerList(void* list)
{
    xl6HttpListenerListDrop(list);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpListenerListPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.listeners", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyListenerList
};

size_t xl6HttpListenerListCount(const XL6HttpListenerList* list)
{
    return list->count;
}

bool xl6HttpListenerListAdd(XL6HttpListenerList* list, xvalue* address, const XL6HttpListenConfig* config)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!borrowHandle(address, xl6NetAddressHandlePolicyV1Get(), &access)) return false;
    xnetlistenconfig item = {0};
    item.Address = *(const xnetaddr*)access.raw;
    if (!xl6NativeHandleAccessEndV1(&access)) return false;
    configureListen(&item, config);
    if (list->count == list->capacity) {
        if (list->capacity > SIZE_MAX / sizeof(item) / 2) {
            xrtSetErrorKind(XERR_RANGE);
            return false;
        }
        size_t capacity = list->capacity * 2;
        bool local = list->entries == list->local;
        xnetlistenconfig* grown = xrtRealloc(local ? NULL : list->entries, capacity * sizeof(item));
        if (!grown) return false;
        if (local) memcpy(grown, list->local, sizeof(list->local));
        list->entries = grown;
        list->capacity = capacity;
    }
    list->entries[list->count++] = item;
    return true;
}

static void configureService(xhttpserverconfig* output, const XL6HttpServiceConfig* config)
{
    xrtHttpServerConfigInit(output);
    output->Network.AcceptQueueLimit = config->AcceptQueueLimit;
    output->Network.SharedPort = config->SharedPort;
    output->Network.Mode = config->ReusePort ? XNET_SERVER_REUSE_PORT : XNET_SERVER_SHARED;
    configureListen(&output->Network.Listen, &config->Listen);
    output->Http1 = config->Http1;
    output->WriteSize = config->WriteSize;
    output->HeaderTimeout = config->HeaderTimeout;
    output->BodyTimeout = config->BodyTimeout;
    output->RequestTimeout = config->RequestTimeout;
    output->IdleTimeout = config->IdleTimeout;
    output->WriteTimeout = config->WriteTimeout;
    output->MaxConnections = config->MaxConnections;
    output->MaxInformations = config->MaxInformations;
}

/* XRT copies the endpoint descriptions during startup. End the address
 * borrow before entering the engine, including on the allocation path. */
static bool startMany(ServiceStart* start, xvalue* engine, xvalue* addresses)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!borrowHandle(addresses, xl6NetAddressListHandlePolicyV1Get(), &access)) return false;
    const xnetaddrlist* list = access.raw;
    size_t count = xrtNetAddrListCount(list);
    xnetlistenconfig local[3];
    xnetlistenconfig* extra = local;
    xnetserverconfig* group = &start->Config.Network;
    bool ok = false;
    if (!count || count - 1 > SIZE_MAX / sizeof(*extra)) {
        xrtSetErrorKind(XERR_RANGE);
    } else {
        if (count > 4) extra = xrtMalloc((count - 1) * sizeof(*extra));
        if (extra) {
            group->Listen.Address = *xrtNetAddrListGet(list, 0);
            for (size_t i = 1; i < count; ++i) {
                extra[i - 1] = group->Listen;
                extra[i - 1].Address = *xrtNetAddrListGet(list, i);
            }
            group->AdditionalCount = count - 1;
            group->Additional = count > 1 ? extra : NULL;
            ok = true;
        }
    }
    xerror* primary = ok ? NULL : xrtTakeError();
    if (!xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (ok) ok = xl6ForeignNetClientVisitV1(engine, NULL, startOnEngine, start);
    if (extra != local && extra) xrtFree(extra);
    if (primary) xrtSetErrorTake(primary);
    return ok;
}

typedef struct ServiceEndpoints {
    xvalue* address;
    bool many;
    const XL6HttpListenerList* listeners;
} ServiceEndpoints;

static bool launch(ServiceStart* start, xvalue* engine, ServiceEndpoints endpoints)
{
    if (endpoints.listeners) {
        const XL6HttpListenerList* list = endpoints.listeners;
        if (!list->count) {
            xrtSetErrorKind(XERR_RANGE);
            return false;
        }
        /* The call pins the list until XRT has copied all descriptions. */
        xnetserverconfig* group = &start->Config.Network;
        group->Listen = list->entries[0];
        group->AdditionalCount = list->count - 1;
        group->Additional = group->AdditionalCount ? list->entries + 1 : NULL;
        return xl6ForeignNetClientVisitV1(engine, NULL, startOnEngine, start);
    }
    xvalue* address = endpoints.address;
    if (endpoints.many) return startMany(start, engine, address);
    XL6_NativeHandleAccessV1 access = {0};
    if (!borrowHandle(address, xl6NetAddressHandlePolicyV1Get(), &access)) return false;
    start->Config.Network.Listen.Address = *(const xnetaddr*)access.raw;
    if (!xl6NativeHandleAccessEndV1(&access)) return false;
    return xl6ForeignNetClientVisitV1(engine, NULL, startOnEngine, start);
}

static void releaseRouterTls(xhttpserver* server, void* data)
{
    (void)server;
    xerror* primary = xrtTakeError();
    xrtValueRelease(data);
    if (primary) xrtSetErrorTake(primary);
}

static int startRouter(ServiceEndpoints endpoints, xhttpserverrouter* router, xhttpservermux* mux, xvalue* engine,
    const XL6HttpServiceConfig* config, const xhttpservertlsconfig* tls, xvalue* tlsOwner, xhttpserver** output)
{
    *output = NULL;
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    ServiceStart start = {.Router = router, .Mux = mux, .Tls = tls};
    xrtHttpServerEventsInit(&start.Events);
    if (!handle) return -1;
    configureService(&start.Config, config);
    if (tlsOwner) {
        start.Events.Data = xrtValueRetain(tlsOwner);
        if (!start.Events.Data) return -1;
        start.Events.Shutdown = releaseRouterTls;
    }
    bool started = launch(&start, handle, endpoints);
    if (!start.Native) {
        if (start.Events.Data) releaseRouterTls(NULL, start.Events.Data);
        return -1;
    }
    /* After native startup, only Shutdown may drop the callback owner. */
    if (!started) {
        xl6HttpServiceDropStartup(start.Native);
        return -1;
    }
    *output = start.Native;
    return 0;
}

/* Consume a retained observer even when startup fails. Once XRT returns a
 * server only its shutdown notification may release the observer. */
int xl6HttpRouterObserve(xhttpserverrouter* router, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, const xhttpserverevents* observer, xhttpserver** output)
{
    *output = NULL;
    ServiceStart start = {.Router = router, .Events = *observer};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    configureService(&start.Config, config);
    bool ok = handle && launch(&start, handle, (ServiceEndpoints){.address = address});
    if (!start.Native) {
        observer->Shutdown(NULL, observer->Data);
        return -1;
    }
    if (!ok) {
        xl6HttpServiceDropStartup(start.Native);
        return -1;
    }
    *output = start.Native;
    return 0;
}

int xl6HttpServerRouterStart(xhttpserverrouter* router, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return startRouter((ServiceEndpoints){.address = address}, router, NULL, engine, config, NULL, NULL, output);
}

int xl6HttpServerRouterStartMany(xhttpserverrouter* router, xvalue* engine, xvalue* addresses,
    const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return startRouter((ServiceEndpoints){.address = addresses, .many = true}, router, NULL, engine, config, NULL, NULL, output);
}

int xl6HttpEventSetOpen(const XL6HttpEventHandlers* handlers, const XL6HttpServiceOwner* owner,
    XL6HttpEventSet** output)
{
    *output = NULL;
    XL6HttpEventSet* set = xrtMalloc(sizeof(*set));
    if (!set) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(set);
        return -1;
    }
    *set = (XL6HttpEventSet){*handlers, *owner};
    *output = set;
    return 0;
}

void xl6HttpEventSetDrop(XL6HttpEventSet* set)
{
    xerror* primary = xrtTakeError();
    (void)set->Owner.Drop(set->Owner.reference.Data);
    xrtFree(set);
    if (primary) xrtSetErrorTake(primary);
}

static bool destroyEventSet(void* raw)
{
    xl6HttpEventSetDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpEventSetPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.events", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyEventSet
};

static int startService(ServiceEndpoints endpoints, xhttpserverrouter* router, xhttpservermux* mux, xvalue* engine, const XL6HttpServiceConfig* config,
    const xhttpservertlsconfig* tls, xvalue* tlsOwner, const XL6HttpServiceHandlers* handlers,
    const XL6HttpServiceOwner* owner, const XL6HttpEventHandlers* events, xhttpserver** output)
{
    *output = NULL;
    xvalue* engineHandle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    ServiceStart start = {.Router = router, .Mux = mux, .Tls = tls};
    if (!engineHandle) return -1;
    configureService(&start.Config, config);

    ServiceCallbacks* callbacks = xrtMalloc(events ? sizeof(ServiceEvents) : sizeof(*callbacks));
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
    xrtHttpServerEventsInit(&start.Events);
    if (events) {
        ServiceEvents* extended = (ServiceEvents*)callbacks;
        extended->Headers = events->Headers;
        extended->Body = events->Body;
        extended->Notice = events->Notice;
        if (events->Headers) start.Events.Headers = serviceHeaders;
        if (events->Body) start.Events.Body = serviceBody;
        if (events->Notice) {
            start.Events.Open = serviceOpen;
            start.Events.Close = serviceClose;
            start.Events.Error = serviceError;
        }
    }
    /* Preserve XRT's own 404, method handling and unmatched-host response
     * when the application only installs observers or streaming events. */
    if (handlers->Request) start.Events.Request = request;
    start.Events.Shutdown = shutdownService;
    start.Events.Data = callbacks;
    bool started = launch(&start, engineHandle, endpoints);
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
    return startService((ServiceEndpoints){.address = address}, NULL, NULL, engine, config, NULL, NULL, handlers, owner, NULL, output);
}

int xl6HttpServiceStartMany(xvalue* engine, xvalue* addresses, const XL6HttpServiceConfig* config,
    const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner, xhttpserver** output)
{
    return startService((ServiceEndpoints){.address = addresses, .many = true}, NULL, NULL, engine, config, NULL, NULL, handlers, owner, NULL, output);
}

static int startTls(ServiceEndpoints endpoints, xhttpserverrouter* router, xhttpservermux* mux, xvalue* engine, const XL6HttpServiceConfig* config,
    xvalue* context, xvalue* options, const XL6HttpServiceHandlers* handlers,
    const XL6HttpServiceOwner* owner, const XL6HttpEventHandlers* events, xhttpserver** output)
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
    int result = (router || mux) && !events
        ? startRouter(endpoints, router, mux, engine, config, &tls, tlsOwner, output)
        : startService(endpoints, router, mux, engine, config, &tls, tlsOwner, handlers, owner, events, output);
    xerror* primary = result ? xrtTakeError() : NULL;
    if (!xl6NativeHandleAccessEndV1(&roleAccess) && !result) {
        xl6HttpServiceDropStartup(*output);
        *output = NULL;
        result = -1;
    }
    if (primary) xrtSetErrorTake(primary);
    return result;
}

static int startWithEvents(ServiceEndpoints endpoints, xhttpserverrouter* router, xhttpservermux* mux,
    xvalue* engine, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* set, xhttpserver** output)
{
    const XL6HttpEventHandlers* events = &set->Handlers;
    XL6HttpServiceHandlers callbacks = {events->Request, events->Shutdown, events->Data};
    /* Take a separate owner for this server. Closing the public set or
     * starting another listener never invalidates a running callback. */
    if (context) return startTls(endpoints, router, mux, engine, config, context, options,
        &callbacks, &set->Owner, events, output);
    return startService(endpoints, router, mux, engine, config, NULL, NULL,
        &callbacks, &set->Owner, events, output);
}

int xl6HttpStartWithEvents(xhttpserverrouter* router, xhttpservermux* mux, bool many,
    xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* set, xhttpserver** output)
{
    return startWithEvents((ServiceEndpoints){.address = address, .many = many}, router, mux,
        engine, config, context, options, set, output);
}

int xl6HttpStartListed(xhttpserverrouter* router, xhttpservermux* mux, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner,
    XL6HttpEventSet* events, xhttpserver** output)
{
    ServiceEndpoints endpoints = {.listeners = list};
    if (events) return startWithEvents(endpoints, router, mux, engine, config, context, options, events, output);
    if (context) return startTls(endpoints, router, mux, engine, config, context, options,
        handlers, owner, NULL, output);
    if (handlers) return startService(endpoints, router, mux, engine, config, NULL, NULL,
        handlers, owner, NULL, output);
    return startRouter(endpoints, router, mux, engine, config, NULL, NULL, output);
}

int xl6HttpServiceStartTls(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config,
    xvalue* context, xvalue* options, const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner,
    xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = address}, NULL, NULL, engine, config, context, options, handlers, owner, NULL, output);
}

int xl6HttpServiceStartManyTls(xvalue* engine, xvalue* addresses, const XL6HttpServiceConfig* config,
    xvalue* context, xvalue* options, const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner,
    xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = addresses, .many = true}, NULL, NULL, engine, config, context, options, handlers, owner, NULL, output);
}

int xl6HttpServerRouterStartTls(xhttpserverrouter* router, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = address}, router, NULL, engine, config, context, options, NULL, NULL, NULL, output);
}

int xl6HttpServerRouterStartManyTls(xhttpserverrouter* router, xvalue* engine, xvalue* addresses,
    const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = addresses, .many = true}, router, NULL, engine, config, context, options, NULL, NULL, NULL, output);
}

int xl6HttpServerMuxStart(xhttpservermux* mux, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return startRouter((ServiceEndpoints){.address = address}, NULL, mux, engine, config, NULL, NULL, output);
}

int xl6HttpServerMuxStartMany(xhttpservermux* mux, xvalue* engine, xvalue* addresses,
    const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return startRouter((ServiceEndpoints){.address = addresses, .many = true}, NULL, mux, engine, config, NULL, NULL, output);
}

int xl6HttpServerMuxStartTls(xhttpservermux* mux, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = address}, NULL, mux, engine, config, context, options, NULL, NULL, NULL, output);
}

int xl6HttpServerMuxStartManyTls(xhttpservermux* mux, xvalue* engine, xvalue* addresses,
    const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return startTls((ServiceEndpoints){.address = addresses, .many = true}, NULL, mux, engine, config, context, options, NULL, NULL, NULL, output);
}

static bool destroyService(void* raw)
{
    xrtHttpServerDestroy(raw);
    return true;
}

static bool destroyStaticPath(void* raw)
{
    xl6StaticPathDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6StaticPathPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.static-path", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyStaticPath
};

static bool destroyIndex(void* raw)
{
    xrtHttpRouterDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpRouterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.index", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyIndex
};

/* Views borrow the call's text or the frozen index. No descriptor survives the visit. */
enum { XL6_HTTP_LOCAL_SLOTS = 8 };

static void* routeStorage(size_t capacity, size_t width, void* local)
{
    if (capacity <= XL6_HTTP_LOCAL_SLOTS) return local;
    if (capacity > SIZE_MAX / width) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    return xrtMalloc(capacity * width);
}

int xl6HttpRouteMatch(xstrview pattern, xstrview path, size_t capacity,
    XL6HttpRouteVisitor visit, void* user, int* status, size_t* count)
{
    xhttprouteparam local[XL6_HTTP_LOCAL_SLOTS];
    xhttprouteparam* items = routeStorage(capacity, sizeof(*items), local);
    if (!items) return -1;
    *status = xrtHttpRouteMatch(pattern, path, items, capacity, count);
    if (*status == XHTTP_ROUTE_MATCH && visit) {
        const XL6HttpRouteParams captures = {items, *count};
        visit(&captures, user);
    }
    if (items != local) xrtFree(items);
    return *status == XHTTP_ROUTE_ERROR ? -1 : 0;
}

int xl6HttpRouterMatch(const xhttprouter* router, xstrview method, xstrview path, size_t capacity,
    XL6HttpRouteVisitor visit, void* user, int* status, size_t* count,
    uint32* flags, xstrview* registered, xstrview* pattern, size_t* tag)
{
    xhttprouteparam local[XL6_HTTP_LOCAL_SLOTS];
    xhttprouteparam* items = routeStorage(capacity, sizeof(*items), local);
    xhttproutermatch match;
    if (!items) return -1;
    *status = xrtHttpRouterMatch(router, method, path, items, capacity, count, &match);
    if (*status == XHTTP_ROUTER_MATCH || *status == XHTTP_ROUTER_MORE) {
        *flags = match.Flags;
        *registered = match.Method;
        *pattern = match.Pattern;
        *tag = (size_t)(uintptr_t)match.Value;
        if (*status == XHTTP_ROUTER_MATCH && visit) {
            const XL6HttpRouteParams captures = {items, *count};
            visit(&captures, user);
        }
    }
    if (items != local) xrtFree(items);
    return *status == XHTTP_ROUTER_ERROR ? -1 : 0;
}

int xl6HttpRouterMethods(const xhttprouter* router, xstrview path, size_t capacity,
    XL6HttpMethodsVisitor visit, void* user, int* status, size_t* count)
{
    xstrview local[XL6_HTTP_LOCAL_SLOTS];
    xstrview* items = routeStorage(capacity, sizeof(*items), local);
    if (!items) return -1;
    *status = xrtHttpRouterMethods(router, path, items, capacity, count);
    if (*status == XHTTP_ROUTER_MATCH && visit) {
        const XL6HttpRouteMethods methods = {items, *count};
        visit(&methods, user);
    }
    if (items != local) xrtFree(items);
    return *status == XHTTP_ROUTER_ERROR ? -1 : 0;
}

static bool destroyRouter(void* raw)
{
    xrtHttpServerRouterDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpServerRouterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.router", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyRouter
};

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
