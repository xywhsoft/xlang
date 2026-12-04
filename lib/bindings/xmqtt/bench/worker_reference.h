#ifndef XMQTT_BENCH_WORKER_REFERENCE_H
#define XMQTT_BENCH_WORKER_REFERENCE_H

#include "reference.h"

bool xmqttBenchWorkerOpen(void* file);
bool xmqttBenchWorkerAppend(int count, xbytesview payload);
bool xmqttBenchWorkerClose(void);
void xmqttBenchWorkerMarkCounts(int index);
void xmqttBenchWorkerPrintCounts(int mode, int count);

#endif
