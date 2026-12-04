#ifndef XLANG_XMQTT_BENCH_TCP_CLIENT_H
#define XLANG_XMQTT_BENCH_TCP_CLIENT_H
#include "xlang_xmqtt_client.h"

bool xmqttBenchTcpStart(uint16 port);
bool xmqttBenchTcpConnect(void);
bool xmqttBenchTcpReady(void);
bool xmqttBenchTcpInfo(int count);
bool xmqttBenchTcpPublish(int count);
bool xmqttBenchTcpRetire(void);
bool xmqttBenchTcpStop(void);
#endif
