#ifndef XLANG_XMQTT_BENCH_TCP_WS_H
#define XLANG_XMQTT_BENCH_TCP_WS_H

#include "xlang_xmqtt_client.h"

bool xmqttBenchWsPrepare(uint16 port);
bool xmqttBenchWsConnect(void);
bool xmqttBenchWsReady(void);
bool xmqttBenchWsPublish(uint16 identifier);
bool xmqttBenchWsPublished(uint16 identifier);
bool xmqttBenchWsRetire(void);
bool xmqttBenchWsStop(void);
#endif
