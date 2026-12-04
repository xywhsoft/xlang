#ifndef XLANG_XMQTT_BENCH_REFERENCE_H
#define XLANG_XMQTT_BENCH_REFERENCE_H

#include <xlang_xmqtt.h>

uint64 xmqttBenchTicks(void);
uint64 xmqttBenchFrequency(void);
int64 xmqttBenchReference(int workload, int count, xbytesview input);
int64 xmqttBenchWrite(int count, xbytesview input, void* output, size_t capacity);
void xmqttBenchStartCounts(void);
void xmqttBenchPrintCounts(int workload, int mode, int count);

#endif
