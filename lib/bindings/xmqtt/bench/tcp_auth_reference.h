#ifndef XLANG_XMQTT_BENCH_TCP_AUTH_H
#define XLANG_XMQTT_BENCH_TCP_AUTH_H
#include "xlang_xmqtt_client.h"

bool xmqttBenchAuthStart(uint16 port);
bool xmqttBenchAuthConnect(void);
bool xmqttBenchAuthRespond(void);
bool xmqttBenchAuthReady(void);
bool xmqttBenchAuthReauthenticate(void);
bool xmqttBenchAuthVerifyReauthentication(void);
bool xmqttBenchAuthRetire(void);
bool xmqttBenchAuthStop(void);
#endif
