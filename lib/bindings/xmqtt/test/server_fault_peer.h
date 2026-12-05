#ifndef XMQTT_SERVER_FAULT_PEER_H
#define XMQTT_SERVER_FAULT_PEER_H
#include "xlang_xmqtt_server.h"

bool xmqttTestFailServerCreate(XL6XmqttServer*, xvalue*, const XL6XmqttServerConfig*);
bool xmqttTestFailServerListen(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*);
#endif
