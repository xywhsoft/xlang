#include "server_reference.h"
#include <xl_foreign_net.h>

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

static bool start(xnetengine* engine, const xtlsclientconfig* tls, void* result)
{
    (void)tls;
    xhttpserverconfig config;
    xrtHttpServerConfigInit(&config);
    if (!xrtNetAddrLoopback(&config.Network.Listen.Address, XNET_FAMILY_IPV4, 0)) return false;
    const xhttpserverevents events = {.Request = respond};
    xhttpserver** output = result;
    *output = xrtHttpServerStart(engine, &config, &events);
    return *output != NULL;
}

void* xhttpServiceBenchStart(xvalue* engine)
{
    xhttpserver* server = NULL;
    if (xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")), NULL, start, &server))
        return server;
    if (server) {
        (void)xrtHttpServerAbort(server);
        xrtHttpServerDestroy(server);
    }
    return NULL;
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
