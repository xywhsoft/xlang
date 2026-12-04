#ifndef XMQTT_TEST_TCP_CLIENT_FAULT_PEER_H
#define XMQTT_TEST_TCP_CLIENT_FAULT_PEER_H
#include "xlang_xmqtt_client.h"

bool xmqttTestFailClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* address,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet);
#endif
