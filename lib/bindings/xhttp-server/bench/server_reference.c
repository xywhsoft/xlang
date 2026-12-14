#include "server_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include "xhttp_service_tls_role.h"
#include <xl_foreign_net.h>

typedef struct ServiceBenchStart {
    xhttpserver* server;
    const xhttpservertlsconfig* tls;
    xvalue* selector;
} ServiceBenchStart;

void xhttpServiceBenchHeap(ServiceHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (ServiceHeap){heap.AllocCount, heap.ReallocCount};
}

static void respond(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* request, void* data)
{
    (void)server;
    (void)request;
    (void)data;
    if (xrtHttpConnReply(connection, 200, XRT_STR_LITERAL("text/plain"), XRT_BYTES_LITERAL("hello")) != XNET_RESULT_OK)
        (void)xrtHttpConnAbort(connection);
}

static bool start(xnetengine* engine, const xtlsclientconfig* tls, void* opaque)
{
    (void)tls;
    xhttpserverconfig config;
    xrtHttpServerConfigInit(&config);
    if (!xrtNetAddrLoopback(&config.Network.Listen.Address, XNET_FAMILY_IPV4, 0)) return false;
    const xhttpserverevents events = {.Request = respond};
    ServiceBenchStart* input = opaque;
    input->server = input->tls ? xrtHttpServerStartTls(engine, &config, input->tls, &events)
        : xrtHttpServerStart(engine, &config, &events);
    return input->server != NULL;
}

static void* startServer(xvalue* engine, XL6_ForeignNetClientVisitV1 visit,
    const xhttpservertlsconfig* tls, xvalue* selector)
{
    ServiceBenchStart input = {.tls = tls, .selector = selector};
    if (xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")), NULL, visit, &input))
        return input.server;
    if (input.server) {
        (void)xrtHttpServerAbort(input.server);
        xrtHttpServerDestroy(input.server);
    }
    return NULL;
}

void* xhttpServiceBenchStart(xvalue* engine)
{
    return startServer(engine, start, NULL, NULL);
}

static void replyParam(xhttpserver* server, xhttpconn* connection, const xhttpserverrequest* request,
    const xhttprouteparam* params, size_t count, ptr data)
{
    (void)server;
    (void)request;
    (void)data;
    const xhttprouteparam* id = xrtHttpRouteParam(params, count, XRT_STR_LITERAL("id"));
    if (!id || xrtHttpConnReply(connection, 200, XRT_STR_LITERAL("text/plain"),
            (xbytesview){(const uint8*)id->Value.Data, id->Value.Size}) != XNET_RESULT_OK)
        (void)xrtHttpConnAbort(connection);
}

static void releaseSelector(xhttpserver* server, void* data)
{
    (void)server;
    xrtValueRelease(data);
}

static bool startRouter(xnetengine* engine, const xtlsclientconfig* tls, void* opaque)
{
    (void)tls;
    ServiceBenchStart* start = opaque;
    xhttpserverconfig config;
    xrtHttpServerConfigInit(&config);
    if (!xrtNetAddrLoopback(&config.Network.Listen.Address, XNET_FAMILY_IPV4, 0)) return false;
    xhttprouterconfig limits;
    xrtHttpRouterConfigInit(&limits);
    xhttpserverrouter* router = xrtHttpServerRouterCreate(&limits);
    if (!router) return false;
    if (xrtHttpServerRoute(router, XRT_STR_LITERAL("GET"), XRT_STR_LITERAL("/items/{id}"), replyParam, NULL) &&
        xrtHttpServerRouterFreeze(router)) {
        xhttpserverevents events = {0};
        if (start->selector) {
            events.Shutdown = releaseSelector;
            events.Data = xrtValueRetain(start->selector);
        }
        if (!start->selector || events.Data) {
            start->server = start->tls
                ? xrtHttpServerRouterStartTls(engine, &config, start->tls, router, events.Data ? &events : NULL)
                : xrtHttpServerRouterStart(engine, &config, router, NULL);
            if (!start->server && events.Data) xrtValueRelease(events.Data);
        }
    }
    xrtHttpServerRouterDestroy(router);
    return start->server != NULL;
}

void* xhttpServiceBenchStartRouter(xvalue* engine)
{
    return startServer(engine, startRouter, NULL, NULL);
}

static void* startTlsServer(xvalue* engine, xvalue* context, XL6_ForeignNetClientVisitV1 visit)
{
    xvalue* handle = xrtValueObjectGet(context, XRT_STR_LITERAL("handle"));
    XL6_NativeHandleAccessV1 access = {0};
    if (!handle || !xl6NativeHandleAccessBeginV1(handle, xl6TlsServerContextHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return NULL;
    const XL6_TlsServerContextV1* role = access.raw;
    xhttpservertlsconfig tls;
    xrtHttpServerTlsConfigInit(&tls);
    tls.Handshake.Context = role->parameters;
    tls.Handshake.Identity = role->identity;
    tls.Handshake.Protocols = role->protocols ? role->protocols->views : NULL;
    tls.Handshake.ProtocolCount = role->protocols ? role->protocols->count : 0;
    tls.Handshake.RequireProtocol = role->requireProtocol;
    xvalue* selector = NULL;
    if (visit == startRouter && role->selector.data) {
        tls.Handshake.Select = role->selector.ops->Select;
        tls.Handshake.SelectContext = role->selector.data;
        selector = access.value;
    }
    xhttpserver* service = startServer(engine, visit, &tls, selector);
    if (xl6NativeHandleAccessEndV1(&access)) return service;
    if (service) {
        (void)xrtHttpServerAbort(service);
        xrtHttpServerDestroy(service);
    }
    return NULL;
}

void* xhttpServiceBenchStartTls(xvalue* engine, xvalue* context)
{
    return startTlsServer(engine, context, start);
}

void* xhttpServiceBenchStartRouterTls(xvalue* engine, xvalue* context)
{
    return startTlsServer(engine, context, startRouter);
}

uint16 xhttpServiceBenchPort(void* server)
{
    xnetaddr local;
    return xrtHttpServerLocal(server, 0, &local) ? local.Port : 0;
}

bool xhttpServiceBenchStop(void* server)
{
    bool ok = xrtHttpServerDrain(server);
    xfuture* wait = ok ? xrtHttpServerWaitAsync(server) : NULL;
    ok = wait && xrtFutureWaitFor(wait, 5000) == XWAIT_OK && xrtFutureState(wait) == XFUTURE_RESOLVED;
    if (wait) xrtFutureDestroy(wait);
    if (!ok) (void)xrtHttpServerAbort(server);
    xrtHttpServerDestroy(server);
    return ok;
}
