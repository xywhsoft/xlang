#ifndef XLANG_XMQTT_BENCH_TCP_TLS_H
#define XLANG_XMQTT_BENCH_TCP_TLS_H

#include "xlang_xmqtt_client.h"

bool xmqttBenchTlsPrepare(xvalue* languageEngine, xvalue* context, uint16 port);
bool xmqttBenchTlsConnect(void);
bool xmqttBenchTlsReady(void);
bool xmqttBenchTlsPublish(uint16 identifier);
bool xmqttBenchTlsPublished(uint16 identifier);
bool xmqttBenchTlsRetire(void);
bool xmqttBenchTlsStop(void);
#endif
