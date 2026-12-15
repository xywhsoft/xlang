#ifndef XL6_XWORK_REFERENCE_H
#define XL6_XWORK_REFERENCE_H

#include "xlang_xwork.h"

typedef struct XworkSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XworkSample;

void xworkSampleHeap(XworkSample* sample);
int xworkReference(size_t count, int scenario, XworkSample* sample);

#endif
