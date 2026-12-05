#ifndef XLANG_XMQTT_BENCH_TCP_STORE_H
#define XLANG_XMQTT_BENCH_TCP_STORE_H
#include "xlang_xmqtt_client.h"

bool xmqttBenchTcpStoreStart(uint16 port, void* file);
bool xmqttBenchTcpStoreConnect(void);
bool xmqttBenchTcpStoreReady(void);
bool xmqttBenchTcpStoreSubmit(uint16 id);
bool xmqttBenchTcpStoreComplete(uint16 id);
bool xmqttBenchTcpStoreRetire(void);
bool xmqttBenchTcpStoreStop(void);
#if defined(XMQTT_FEATURE_XMQTT_RECONNECT_STORE)
bool xmqttBenchTcpStoreReconnectPrepare(uint16 port, void* file);
bool xmqttBenchTcpStoreReconnectStart(void);
bool xmqttBenchTcpStoreReconnectOnline(uint64 generation);
bool xmqttBenchTcpStoreReconnectCut(void);
bool xmqttBenchTcpStoreReconnectDrained(void);
bool xmqttBenchTcpStoreReconnectRetire(void);
bool xmqttBenchTcpStoreReconnectStop(void);
#endif
#endif
