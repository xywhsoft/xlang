#include "server_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include "xhttp_service_tls_role.h"
#include <xl_foreign_net.h>

typedef struct StreamOptions {
    bool copy;
    bool pause;
} StreamOptions;

typedef struct ServiceBenchStart {
    xhttpserver* server;
    const xhttpservertlsconfig* tls;
    xvalue* selector;
    StreamOptions* stream;
} ServiceBenchStart;

void xhttpServiceBenchHeap(ServiceHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (ServiceHeap){heap.AllocCount, heap.ReallocCount};
}

uint64 xhttpServiceBenchListen(int count)
{
    uint64 sum = 0;
    for (int i = 0; i < count; ++i) {
        xhttpserverconfig config;
        xrtHttpServerConfigInit(&config);
        xnetlistenconfig* listen = &config.Network.Listen;
        listen->Backlog = 128 + i;
        listen->Stream.KeepAlive = true;
        sum += listen->Backlog + listen->AcceptConcurrency + listen->Stream.ReadSize
            + listen->Stream.KeepAlive;
    }
    return sum;
}

/* Keep each prepared config observable even in optimized native builds. */
static size_t countListeners(const xnetserverconfig* group)
{
    return group->AdditionalCount + 1;
}

static xnetaddr benchAddresses[5];

bool xhttpServiceBenchPrepareList(void)
{
    for (int j = 0; j < 5; ++j)
        if (!xrtNetAddrLoopback(&benchAddresses[j], XNET_FAMILY_IPV4, (uint16)(j + 1))) return false;
    return true;
}

uint64 xhttpServiceBenchList(int count, int width)
{
    if (width != 2 && width != 5) return 0;
    size_t (*volatile observe)(const xnetserverconfig*) = countListeners;
    uint64 sum = 0;
    for (int i = 0; i < count; ++i) {
        xhttpserverconfig config;
        xnetlistenconfig extra[4];
        xrtHttpServerConfigInit(&config);
        xnetserverconfig* group = &config.Network;
        group->Listen.Distribution = XNET_ACCEPT_LOCAL;
        group->Listen.Affinity = (uint64)i;
        group->Listen.Address = benchAddresses[0];
        for (int j = 1; j < width; ++j) {
            extra[j - 1] = group->Listen;
            extra[j - 1].Affinity = (uint64)i + 1;
            extra[j - 1].Address = benchAddresses[j];
        }
        group->Additional = extra;
        group->AdditionalCount = width - 1;
        sum += observe(group);
    }
    return sum;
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

static void* startServer(xvalue* engine, XL6_ForeignNetClientVisitV1 visit, ServiceBenchStart input)
{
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
    return startServer(engine, start, (ServiceBenchStart){0});
}

static xhttpserverbodypolicy selectStream(xhttpserver* server, xhttpconn* conn, const xhttpserverrequest* request,
    const xhttprouteparam* params, size_t count, ptr data)
{
    (void)server; (void)request; (void)params; (void)count; (void)data;
    return xrtHttpConnSetRequestBodyLimit(conn, 5) ? XHTTP_SERVER_BODY_STREAM : XHTTP_SERVER_BODY_REJECT;
}

static bool consumeStream(xhttpserver* server, xhttpconn* conn, const xhttpserverrequest* request,
    const xhttprouteparam* params, size_t count, xbytesview chunk, ptr data)
{
    (void)server; (void)request; (void)params; (void)count;
    const StreamOptions* options = data;
    if (!chunk.Size) return false;
    if (options->copy) {
        void* owned = xrtMemDup(chunk.Data, chunk.Size);
        if (!owned) return false;
        xrtFree(owned);
    }
    return !options->pause || (xrtHttpConnPauseRequestBody(conn) && xrtHttpConnRequestBodyPaused(conn) &&
        xrtHttpConnResumeRequestBody(conn));
}

static void finishStream(xhttpserver* server, xhttpconn* conn, const xhttpserverrequest* request,
    const xhttprouteparam* params, size_t count, ptr data)
{
    (void)server; (void)params; (void)count; (void)data;
    if (xrtHttpServerRequestBodyBytes(request) != 5 || xrtHttpConnReply(conn, 200, XRT_STR_LITERAL("text/plain"),
            XRT_BYTES_LITERAL("ok")) != XNET_RESULT_OK)
        (void)xrtHttpConnAbort(conn);
}

static bool registerStream(xhttpserverrouter* router, StreamOptions* options)
{
    xhttpserverrouteevents events;
    xrtHttpServerRouteEventsInit(&events);
    events.Headers = selectStream;
    events.Body = consumeStream;
    events.Request = finishStream;
    events.Data = options;
    return xrtHttpServerRouteEvents(router, XRT_STR_LITERAL("POST"), XRT_STR_LITERAL("/upload"), &events);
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
    bool registered = start->stream ? registerStream(router, start->stream)
        : xrtHttpServerRoute(router, XRT_STR_LITERAL("GET"), XRT_STR_LITERAL("/items/{id}"), replyParam, NULL);
    if (registered && xrtHttpServerRouterFreeze(router)) {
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
    return startServer(engine, startRouter, (ServiceBenchStart){0});
}

void* xhttpServiceBenchStartStream(xvalue* engine, bool copy, bool pause)
{
    static StreamOptions inspect = {0}, duplicate = {.copy = true}, suspend = {.pause = true};
    if (copy && pause) return NULL;
    return startServer(engine, startRouter, (ServiceBenchStart){.stream = copy ? &duplicate : pause ? &suspend : &inspect});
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
    xhttpserver* service = startServer(engine, visit, (ServiceBenchStart){.tls = &tls, .selector = selector});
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
