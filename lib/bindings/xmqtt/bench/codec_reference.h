#ifndef XLANG_XMQTT_CODEC_BENCH_REFERENCE_H
#define XLANG_XMQTT_CODEC_BENCH_REFERENCE_H

#include "reference.h"

int64 xmqttCodecBenchRead(int count, xbytesview input, bool mqtt5);
int64 xmqttCodecBenchMeasure(int count);
int64 xmqttCodecBenchWrite(int count, void* output, size_t capacity, bool mqtt5);

#endif
