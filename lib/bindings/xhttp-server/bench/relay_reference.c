#include "relay_reference.h"
#include <stdlib.h>

void relayBenchRead(RelaySample* result)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *result = (RelaySample){0, heap.AllocCount, heap.ReallocCount};
}

/* Match the one-way slot contract, including dropping an unsuccessful retain. */
static bool publish(xhttpconn* connection, xatomicptr* slot)
{
    if (!xrtHttpConnRef(connection)) abort();
    void* empty = NULL;
    if (xrtAtomicPtrCompareExchange(slot, &empty, connection, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return true;
    xrtHttpConnDestroy(connection);
    return false;
}

void relayBenchNative(xhttpconn* connection, int count, bool occupied, bool direct, RelaySample* result)
{
    xatomicptr slots[1000];
    if (count < 1 || count > 1000) abort();
    for (int i = 0; i < count; ++i) {
        xrtAtomicPtrInit(&slots[i], NULL);
        if (occupied && !publish(connection, &slots[i])) abort();
    }
    RelaySample before, after;
    *result = (RelaySample){0};
    if (direct) {
        for (int i = 0; i < count; ++i) {
            xatomicptr* target = &slots[i];
            relayBenchRead(&before);
            double start = xrtTimer();
            if (publish(connection, target) == occupied) abort();
            double elapsed = xrtTimer() - start;
            relayBenchRead(&after);
            result->Seconds += elapsed;
            result->Allocations += after.Allocations - before.Allocations;
            result->Reallocations += after.Reallocations - before.Reallocations;
        }
    } else {
        relayBenchRead(&before);
        double start = xrtTimer();
        for (int i = 0; i < count; ++i)
            if (publish(connection, &slots[i]) == occupied) abort();
        double elapsed = xrtTimer() - start;
        relayBenchRead(&after);
        *result = (RelaySample){elapsed, after.Allocations - before.Allocations,
                                after.Reallocations - before.Reallocations};
    }
    for (int i = 0; i < count; ++i) {
        xhttpconn* saved = xrtAtomicPtrLoad(&slots[i], XMEMORY_ACQUIRE);
        if (saved != connection || xrtHttpConnState(saved) != XHTTP_CONN_CLOSED) abort();
        xrtHttpConnDestroy(saved);
    }
}
