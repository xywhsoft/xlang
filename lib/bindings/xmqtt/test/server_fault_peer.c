#include "server_fault_peer.h"

bool xmqttTestFailServerCreate(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* config)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool created = xl6XmqttServerStart(server, engine, config, NULL, NULL, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !created;
}

bool xmqttTestFailServerListen(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* config)
{
    uint16 port = UINT16_MAX;
    if (!xrtMemDebugFailAfter(0)) return false;
    int result = xl6XmqttServerListenTcp(server, address, config, &port);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !result && port == UINT16_MAX;
}

bool xmqttTestFailServerTlsListen(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* config,
    xvalue* tls, size_t budget)
{
    uint16 port = UINT16_MAX;
    if (!xrtMemDebugFailAfter(budget)) return false;
    int result = xl6XmqttServerListenTls(server, address, config, tls, &port);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !result && port == UINT16_MAX;
}

bool xmqttTestFailAuthReply(XL6XmqttServerAuthRequest* request, xvalue* value)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool stored = xl6XmqttServerAuthSetReply(request, value);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    xvalue* state = NULL;
    bool clean = xl6XmqttServerAuthGetExchange(request, &state) == 0 && xrtValueType(state) == XVALUE_NULL;
    xrtValueRelease(state);
    return injected && !stored && clean;
}
