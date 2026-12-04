#ifndef XLANG_XJWT_BENCH_REFERENCE_H
#define XLANG_XJWT_BENCH_REFERENCE_H

#include <xlang_xjwt.h>

uint64_t xjwtBenchTicks(void);
uint64_t xjwtBenchFrequency(void);
char* xjwtBenchPrepareToken(const xvalue* claims);
int64_t xjwtBenchReference(int workload, int count, const xvalue* claims,
    const char* token, const char* pem);
void xjwtBenchStartCounts(void);
void xjwtBenchPrintCounts(int workload, int mode, int count);

#endif
