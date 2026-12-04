#ifndef XLANG_XMQTT_SESSION_IMAGE_BENCH_H
#define XLANG_XMQTT_SESSION_IMAGE_BENCH_H

#include <xlang_xmqtt.h>

bool xmqttImageBenchInit(void);
void xmqttImageBenchClose(void);
int64 xmqttImageBenchSize(int count, size_t expected);
int64 xmqttImageBenchWrite(int count, size_t expected);
int64 xmqttImageBenchRestore(int count, xbytesview image);

#endif
