#ifndef XL6_XACME_REFERENCE_H
#define XL6_XACME_REFERENCE_H

#include "xrt_decl.h"
#include "xacme_decl.h"

typedef struct XacmeSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XacmeSample;

void xacmeSampleHeap(XacmeSample* sample);
int xacmeReference(size_t count, int scenario, XacmeSample* sample);

#endif
