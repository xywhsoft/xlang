#include "tcp_client_fault_peer.h"

bool xmqttTestFailClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool connected = xl6XmqttClientConnect(client, engine, address, 0, config, packet, NULL, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !connected;
}

bool xmqttTestFailClientSessionConnect(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, XL6_ForeignView* session, XL6XmqttPacket* packet)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool connected = xl6XmqttClientConnectSession(client, engine, address, 0, config, session, packet,
        NULL, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !connected;
}

bool xmqttTestFailClientDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6XmqttPacket* packet)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool connected = xl6XmqttClientDial(client, engine, resolver, host, port, 0, config, dial, packet,
        NULL, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !connected;
}

bool xmqttTestFailClientAuth(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties)
{
    if (!xrtMemDebugFailAfter(0)) return false;
    bool connected = xl6XmqttClientConnectAuth(client, engine, address, 0, config, auth, packet,
        properties, NULL, NULL, NULL, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    xrtClearError();
    return injected && !connected;
}
