#ifndef XLANG_XMQTT_BENCH_SERVER_RETAINED_REFERENCE_H
#define XLANG_XMQTT_BENCH_SERVER_RETAINED_REFERENCE_H
#include <xlang_xmqtt_server.h>
bool xmqttRetainedBenchPrepare(void);
uint16 xmqttRetainedBenchStart(void);
bool xmqttRetainedBenchPending(void);
bool xmqttRetainedBenchComplete(void);
bool xmqttRetainedBenchRetire(void);
bool xmqttRetainedBenchShutdown(void);
#endif
