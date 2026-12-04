#include "tls_client_fault_peer.h"

static bool observed;

bool xmqttTestFailClientTls(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    XL6XmqttPacket* packet, xtlsidentity* identity)
{
    observed = false;
    if (!xrtMemDebugFailAfter(0)) return false;
    const xstrview name = XRT_STR_LITERAL("localhost");
    bool connected = xl6XmqttClientTlsConnect(client, engine, address, 0, config, tls, context,
        name, (xstrview){0}, packet, NULL, NULL, NULL, NULL, NULL, identity, NULL);
    bool injected = xrtMemDebugFailTriggered();
    xrtMemDebugFailClear();
    observed = injected && !connected;
    return observed;
}

bool xmqttTestClientTlsFailureObserved(void) { return observed; }
