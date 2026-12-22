#ifndef XWS_GROUP_BENCH_REFERENCE_H
#define XWS_GROUP_BENCH_REFERENCE_H

#include "xlang_xws_group.h"

typedef struct GroupBenchHeap { uint64 Allocations, Reallocations; } GroupBenchHeap;
void xwsGroupBenchHeap(GroupBenchHeap*);
bool xwsGroupBenchBatch(xwsgroup*, xstrview, int);

bool xwsGroupBenchRead(const xwsgroupop*, int);
#endif
