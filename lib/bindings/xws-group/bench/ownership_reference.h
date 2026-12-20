#ifndef XLANG_XWS_OWNERSHIP_BENCH_REFERENCE_H
#define XLANG_XWS_OWNERSHIP_BENCH_REFERENCE_H

#include <xlang_xws_group.h>

uint64 xwsOwnershipBenchTicks(void);
uint64 xwsOwnershipBenchFrequency(void);
int64 xwsOwnershipBenchReference(int workload, int count, xwsconn* connection,
    xwsgroup* group, xvalue* payload);
void xwsOwnershipBenchStartCounts(void);
void xwsOwnershipBenchPrintCounts(int workload, int mode, int count);

#endif
