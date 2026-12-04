#ifndef XMQTT_BENCH_STORE_CONTINUITY_REFERENCE_H
#define XMQTT_BENCH_STORE_CONTINUITY_REFERENCE_H

#include "reference.h"

bool xmqttBenchContinuityOpen(void* file);
void xmqttBenchContinuityClose(void);
bool xmqttBenchContinuitySession(int count);
bool xmqttBenchContinuityCapture(void* file, int count);
bool xmqttBenchContinuityWrite(void* file);

#endif
