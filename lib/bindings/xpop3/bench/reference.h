#ifndef XL6_XPOP3_REFERENCE_H
#define XL6_XPOP3_REFERENCE_H

#include "xlang_xpop3.h"

typedef struct Pop3Sample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} Pop3Sample;

void xpop3SampleHeap(Pop3Sample* sample);
int xpop3Reference(size_t count, int scenario, Pop3Sample* sample);
int xpop3BufferReference(size_t count, bool query, Pop3Sample* sample);

int xpop3SessionReference(size_t count, uint16 port, Pop3Sample* sample);
int xpop3SettingsReference(size_t count, bool validate, Pop3Sample* sample);

#endif
