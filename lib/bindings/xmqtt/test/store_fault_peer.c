#include "store_fault_peer.h"

static bool triggered;

int xmqttTestStoreRecoverOom(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, uint64 budget, XL6XmqttStoreState** output)
{
    if (!xrtMemDebugFailAfter(budget)) return -1;
    int result = xl6XmqttStoreRecover(recovery, journal, config, binding, clientId, output);
    triggered = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    return result;
}

bool xmqttTestStoreOomTriggered(void) { return triggered; }
