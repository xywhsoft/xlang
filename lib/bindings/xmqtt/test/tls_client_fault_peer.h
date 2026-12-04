#ifndef XMQTT_TEST_TLS_CLIENT_FAULT_PEER_H
#define XMQTT_TEST_TLS_CLIENT_FAULT_PEER_H

#include "xlang_xmqtt_client.h"

bool xmqttTestFailClientTls(XL6XmqttClient*, xvalue*, xvalue*, const XL6XmqttClientConfig*,
    const XL6XmqttClientTlsOptions*, xvalue*, XL6XmqttPacket*, xtlsidentity*);
bool xmqttTestClientTlsFailureObserved(void);
#endif
