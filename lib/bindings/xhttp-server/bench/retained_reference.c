#include "retained_reference.h"

void retainedBenchHeap(RetainedHeap* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (RetainedHeap){heap.AllocCount, heap.ReallocCount};
}

/* Acquire the same closed connection once, outside the native polling loop. */
static bool readPaused(const xhttpconn* conn, void* data)
{
    int n = *(const int*)data;
    for (int i = 0; i < n; ++i)
        if (xrtHttpConnRequestBodyPaused(conn)) return false;
    return true;
}

bool retainedBenchPaused(const XL6HttpConnectionSlot* slot, int n)
{
    return xl6HttpConnectionVisit(slot, readPaused, &n);
}

bool retainedBenchLocal(const xhttpserver* server, int n)
{
    xnetaddr address;
    for (int i = 0; i < n; ++i)
        if (!xrtHttpServerLocal(server, 0, &address) || address.Family != 4 || !address.Port) return false;
    return true;
}

/* The reference and the slot pin the same connection before timing starts. */
bool retainedBenchStatus(const xhttpconn* connection, int n)
{
    for (int i = 0; i < n; ++i) {
        if (xrtHttpConnEndpoint(connection) != 0 || xrtHttpConnSecure(connection) ||
            xrtHttpConnState(connection) != XHTTP_CONN_CLOSED) return false;
    }
    return true;
}

bool retainedBenchRef(xhttpconn* connection, int n, bool clone)
{
    for (int i = 0; i < n; ++i) {
        xhttpconn* sample = clone ? xrtHttpConnRef(connection) : connection;
        if (!sample) return false;
        xhttpconnstate state = xrtHttpConnState(sample);
        if (clone) xrtHttpConnDestroy(sample);
        if (state != XHTTP_CONN_CLOSED) return false;
    }
    return true;
}

bool retainedBenchError(const xhttpconn* connection, int n)
{
    for (int i = 0; i < n; ++i) {
        const xerror* error = xrtHttpConnError(connection);
        if (!error || xrtErrorCode(error) != XHTTP_SERVER_ERROR_PROTOCOL || !xrtErrorCause(error)) return false;
    }
    return true;
}

bool retainedBenchHealthy(const xhttpserver* service, int n)
{
    for (int i = 0; i < n; ++i)
        if (xrtHttpServerError(service)) return false;
    return true;
}

bool retainedBenchRequest(const xhttpserverrequest* request, int n, bool publish)
{
    for (int i = 0; i < n; ++i) {
        xhttpserverrequest* copy = xrtHttpServerRequestRef((xhttpserverrequest*)request);
        if (!copy) return false;
        if (publish) {
            xatomicptr slot;
            xrtAtomicPtrInit(&slot, NULL);
            void* empty = NULL;
            if (!xrtAtomicPtrCompareExchange(&slot, &empty, copy, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) {
                xrtHttpServerRequestDestroy(copy);
                return false;
            }
            copy = xrtAtomicPtrExchange(&slot, NULL, XMEMORY_ACQ_REL);
        }
        size_t headers = xrtHttpServerRequestHeaderCount(copy);
        xrtHttpServerRequestDestroy(copy);
        if (headers != 2) return false;
    }
    return true;
}

bool retainedBenchNetwork(xhttpserver* service, xnetserver* net, int n, bool acquire)
{
    for (int i = 0; i < n; ++i) {
        xnetserver* sample = acquire ? xrtHttpServerNetwork(service) : net;
        if (!sample) return false;
        xnetserverstats stats;
        bool ok = xrtNetServerStats(sample, &stats);
        if (acquire) xrtNetServerDestroy(sample);
        if (!ok || stats.State != XNET_SERVER_OPEN || stats.Endpoints != 1 || stats.Listeners != 1)
            return false;
    }
    return true;
}

bool retainedBenchTransport(xhttpconn* conn, int n, bool tcp)
{
    if (tcp) {
        for (int i = 0; i < n; ++i) {
            const xnetstream* stream = xrtHttpConnTcp(conn);
            xnetstreamstats stats;
            if (!stream || !xrtNetStreamStats(stream, &stats)
                    || stats.State != XNET_STREAM_OPEN || stats.ReceivedBytes != 54)
                return false;
        }
    } else {
        for (int i = 0; i < n; ++i) {
            xnetworkerstats stats;
            if (!xrtNetWorkerStats(xrtHttpConnWorker(conn), &stats) || stats.WaitErrors || stats.TimerErrors)
                return false;
        }
    }
    return true;
}
