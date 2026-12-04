#ifndef XMQTT_BENCH_STORE_WRITER_REFERENCE_H
#define XMQTT_BENCH_STORE_WRITER_REFERENCE_H

#include "reference.h"

bool xmqttBenchWriterInputs(void);
xbytesview xmqttBenchWriterInput(int index);
bool xmqttBenchWriterOpen(void* file);
bool xmqttBenchWriterSeed(void);
bool xmqttBenchWriterAppend(int count);
bool xmqttBenchWriterRead(int count, uint64 key);
bool xmqttBenchWriterClose(void);

#endif
