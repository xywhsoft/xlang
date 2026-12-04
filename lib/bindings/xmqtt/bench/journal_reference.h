#ifndef XLANG_XMQTT_JOURNAL_BENCH_H
#define XLANG_XMQTT_JOURNAL_BENCH_H

#include <xlang_xmqtt.h>

bool xmqttJournalBenchInit(int workload);
bool xmqttJournalBenchReopen(void);
bool xmqttJournalBenchClose(void);
int64 xmqttJournalBenchInfo(int count);
int64 xmqttJournalBenchAppend(int count);
int64 xmqttJournalBenchReplay(int count);
int64 xmqttJournalBenchInitialize(int count);

#endif
