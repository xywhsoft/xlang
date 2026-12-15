#ifndef XLANG_XOAUTH2_BENCH_REFERENCE_H
#define XLANG_XOAUTH2_BENCH_REFERENCE_H

#include <xlang_xoauth2.h>

uint64 xoauth2BenchTicks(void);
uint64 xoauth2BenchFrequency(void);
int64 xoauth2BenchReference(int workload, int count, xoauth2client* reusable);
void xoauth2BenchStartCounts(void);
void xoauth2BenchPrintCounts(int workload, int mode, int count);

#endif
