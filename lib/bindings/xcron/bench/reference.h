#ifndef XLANG_XCRON_BENCH_REFERENCE_H
#define XLANG_XCRON_BENCH_REFERENCE_H

#include <xlang_xcron.h>

uint64 xcronBenchTicks(void);
uint64 xcronBenchFrequency(void);
int64 xcronBenchReference(int workload, int count, const xcronexpression* expression, xstrview rule);
void xcronBenchStartCounts(void);
void xcronBenchPrintCounts(int workload, int mode, int count);

#endif
