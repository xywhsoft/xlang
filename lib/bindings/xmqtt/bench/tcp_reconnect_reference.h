#ifndef XLANG_XMQTT_BENCH_TCP_RECONNECT_H
#define XLANG_XMQTT_BENCH_TCP_RECONNECT_H

#include "xlang_xmqtt_reconnect.h"

bool xmqttBenchReconnectPrepare(uint16 port);
bool xmqttBenchReconnectStart(void);
bool xmqttBenchReconnectOnline(uint64 generation);
bool xmqttBenchReconnectLease(int count, uint64 generation);
bool xmqttBenchReconnectRetire(void);
bool xmqttBenchReconnectStop(void);
#endif
