#include "durable_reconnect_fault_peer.h"

static unsigned references;

static bool hold(const void* data)
{
    if (data != &references) return false;
    ++references;
    return true;
}

static bool drop(const void* data)
{
    if (data != &references || !references) return false;
    --references;
    return true;
}

static void refuse(XL6XmqttReconnectAttempt* attempt, void* data)
{
    (void)data;
    xl6XmqttReconnectAttemptReject(attempt, XMQTT_STATUS_INITIALIZATION);
}

static int64 wall(void* data)
{
    (void)data;
    return 200000;
}

bool xmqttTestFailDurableReconnect(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet, XL6XmqttSession* session, XL6_ForeignView* writer)
{
    if (references || !xrtMemDebugFailAfter(0)) return false;
    const XL6XmqttClientCallbackOwner owner = {.reference = {.Data = &references}, .Hold = hold, .Drop = drop};
    bool created = xl6XmqttReconnectStartStore(controller, engine, pool, 0, config, packet, session, writer,
        wall, NULL, &owner, refuse, NULL, &owner, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return !created && injected && !references;
}
