#ifndef XLANG_XMQTT_PROPERTY_BENCH_REFERENCE_H
#define XLANG_XMQTT_PROPERTY_BENCH_REFERENCE_H

#include "reference.h"

int64 xmqttPropertyBenchRead(int count, xbytesview input);
int64 xmqttPropertyBenchSize(int count);
int64 xmqttPropertyBenchWrite(int count, void* output, size_t capacity);

#endif
