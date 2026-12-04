#ifndef XLANG_XMQTT_SESSION_BENCH_H
#define XLANG_XMQTT_SESSION_BENCH_H

#include <xlang_xmqtt.h>

bool xmqttSessionBenchInit(int workload);
void xmqttSessionBenchClose(void);
int64 xmqttSessionBenchIncoming(int count);
int64 xmqttSessionBenchQos1(int count);
int64 xmqttSessionBenchConnect(int count);
int64 xmqttSessionBenchFactory(int count);

#endif
