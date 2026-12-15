#include "store_writer_peer.h"
#include "../native/xmqtt_store_state_internal.h"

static xatomic32 entered, released;

void xmqttTestResetStoreRead(void)
{
    xrtAtomic32Store(&entered, 0, XMEMORY_RELEASE);
    xrtAtomic32Store(&released, 0, XMEMORY_RELEASE);
}

bool xmqttTestHoldStoreRead(XL6XmqttStoreState* state)
{
    const xmqttstorestate* native = xl6XmqttStoreStateReadBegin(state);
    if (!native) return false;
    xrtAtomic32Store(&entered, 1, XMEMORY_RELEASE);
    double deadline = xrtTimer() + 10;
    while (!xrtAtomic32Load(&released, XMEMORY_ACQUIRE) && xrtTimer() < deadline) xrtSleep(1);
    xmqttstorestateinfo info;
    bool ok = xrtAtomic32Load(&released, XMEMORY_ACQUIRE) && xmqttStoreStateInfo(native, &info);
    xl6XmqttStoreStateReadEnd(state);
    return ok;
}

bool xmqttTestAwaitStoreRead(void)
{
    double deadline = xrtTimer() + 5;
    while (!xrtAtomic32Load(&entered, XMEMORY_ACQUIRE)) {
        if (xrtTimer() >= deadline) return false;
        xrtSleep(1);
    }
    return true;
}

void xmqttTestReleaseStoreRead(void) { xrtAtomic32Store(&released, 1, XMEMORY_RELEASE); }

bool xmqttTestStoreWriterAttachOom(XL6XmqttStoreWriter* writer, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    XL6XmqttStoreState* state, const xmqttstorewriteconfig* config, uint64 budget)
{
    if (!xrtMemDebugFailAfter(budget)) return false;
    bool attached = xl6XmqttStoreWriterAttach(writer, pool, journal, state, config);
    bool triggered = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return triggered && !attached;
}
