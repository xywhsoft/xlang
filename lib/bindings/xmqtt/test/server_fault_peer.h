#ifndef XMQTT_SERVER_FAULT_PEER_H
#define XMQTT_SERVER_FAULT_PEER_H
#include "xlang_xmqtt_server.h"

bool xmqttTestFailServerCreate(XL6XmqttServer*, xvalue*, const XL6XmqttServerConfig*);
bool xmqttTestFailServerListen(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*);
bool xmqttTestFailServerTlsListen(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, size_t);
bool xmqttTestFailServerWsListen(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, size_t);
bool xmqttTestFailServerWssListen(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, size_t);
bool xmqttTestFailAuthReply(XL6XmqttServerAuthRequest*, xvalue*);
bool xmqttTestFailRetainedRestore(XL6XmqttServer*, xvalue*);
bool xmqttTestArmRetainedTakeFault(size_t);
bool xmqttTestObserveRetainedTakeFault(void);
#endif
