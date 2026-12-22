#ifndef XL6_XWORK_REFERENCE_H
#define XL6_XWORK_REFERENCE_H

#include "xlang_xwork.h"

typedef struct XworkSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XworkSample;

void xworkSampleHeap(XworkSample* sample);
bool xworkCheckSnapshots(const xwork_task_snapshot*, const xwork_event_snapshot*, size_t);
int xworkReference(size_t count, int scenario, XworkSample* sample);

#endif
