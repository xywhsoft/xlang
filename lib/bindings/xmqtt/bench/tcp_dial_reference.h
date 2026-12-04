#ifndef XLANG_XMQTT_BENCH_TCP_DIAL_H
#define XLANG_XMQTT_BENCH_TCP_DIAL_H
#include "xlang_xmqtt_client.h"

bool xmqttBenchDialStart(void);
bool xmqttBenchDialHost(uint16 port);
bool xmqttBenchDialEndpoints(uint16 rejected, uint16 broker);
bool xmqttBenchDialReady(void);
bool xmqttBenchDialRetire(void);
bool xmqttBenchDialStop(void);
#endif
