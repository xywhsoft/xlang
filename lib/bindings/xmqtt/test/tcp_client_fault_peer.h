#ifndef XMQTT_TEST_TCP_CLIENT_FAULT_PEER_H
#define XMQTT_TEST_TCP_CLIENT_FAULT_PEER_H
#include "xlang_xmqtt_client.h"

bool xmqttTestFailClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet);
bool xmqttTestFailClientSessionConnect(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, XL6_ForeignView* session, XL6XmqttPacket* packet);
bool xmqttTestFailClientDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6XmqttPacket* packet);
bool xmqttTestFailClientAuth(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties);
#endif
