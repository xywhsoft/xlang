#ifndef XMQTT_BENCH_STORE_REFERENCE_H
#define XMQTT_BENCH_STORE_REFERENCE_H

#include "reference.h"

bool xmqttBenchStorePrepare(void* file);
xbytesview xmqttBenchStoreEncoded(void);
bool xmqttBenchStoreDecode(int count);
bool xmqttBenchStoreEncode(int count);
bool xmqttBenchStoreRecover(void* file, int count);

#endif
