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
