#ifndef XLANG_XHTTP_STRUCTURED_BENCH_REFERENCE_H
#define XLANG_XHTTP_STRUCTURED_BENCH_REFERENCE_H

#include <xlang_xhttp_structured.h>

uint64 xhttpStructuredBenchTicks(void);
uint64 xhttpStructuredBenchFrequency(void);
int64 xhttpStructuredBenchReference(int workload, int count, xbytesview input, void* output, size_t capacity);
void xhttpStructuredBenchStartCounts(void);
void xhttpStructuredBenchPrintCounts(int workload, int mode, int count);

#endif
