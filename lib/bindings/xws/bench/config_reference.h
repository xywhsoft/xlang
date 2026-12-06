#ifndef XWS_CONFIG_REFERENCE_H
#define XWS_CONFIG_REFERENCE_H

#include "xlang_xws.h"

typedef struct XwsBenchHeap {
    uint64 Allocations;
    uint64 Reallocations;
} XwsBenchHeap;

typedef struct XwsConfigBench {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
    uint64 Checksum;
} XwsConfigBench;

void xwsBenchHeap(XwsBenchHeap*);
int xwsBenchConfig(xstrview, int64, XwsConfigBench*);

#endif
