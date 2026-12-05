#ifndef XMQTT_DURABLE_RECONNECT_FAULT_PEER_H
#define XMQTT_DURABLE_RECONNECT_FAULT_PEER_H
#include "xlang_xmqtt_reconnect.h"

bool xmqttTestFailDurableReconnect(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, XL6XmqttSession*, XL6_ForeignView*);
#endif
