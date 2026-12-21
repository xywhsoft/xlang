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

int64_t xjwtBenchReuse(int workload, int count, const char* token,
    const xjwtkey* key, const xjwtjwks* keys);
void xjwtBenchMark(int stage);
void xjwtBenchReportMarks(int kind, int mode);
void xjwtBenchLifecycle(int kind, const char* text);

#endif
