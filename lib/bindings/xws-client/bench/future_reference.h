#ifndef XLANG_XWS_CLIENT_FUTURE_BENCH_REFERENCE_H
#define XLANG_XWS_CLIENT_FUTURE_BENCH_REFERENCE_H

#include <xlang_xws_client_future.h>

uint64 xwsClientFutureBenchTicks(void);
uint64 xwsClientFutureBenchFrequency(void);
int64 xwsClientFutureBenchReference(int workload, int count, xfuture* pending,
    xwsclientresult* reply);
void xwsClientFutureBenchStartCounts(void);
void xwsClientFutureBenchPrintCounts(int workload, int mode, int count);

#endif
