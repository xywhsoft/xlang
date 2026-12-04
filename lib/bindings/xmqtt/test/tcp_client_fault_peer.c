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
