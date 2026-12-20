#ifndef XLANG_XHTTP_CLIENT_BORROW_BENCH_REFERENCE_H
#define XLANG_XHTTP_CLIENT_BORROW_BENCH_REFERENCE_H

#include <xlang_http_client_api.h>

uint64 xhttpClientBorrowBenchTicks(void);
uint64 xhttpClientBorrowBenchFrequency(void);
int64 xhttpClientBorrowBenchReference(int workload, int count, xhttpclient* http,
    xhttpresult* result);
void xhttpClientBorrowBenchStartCounts(void);
void xhttpClientBorrowBenchPrintCounts(int workload, int mode, int count);

#endif
