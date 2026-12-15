#ifndef XL6_XTP_REFERENCE_H
#define XL6_XTP_REFERENCE_H

#include "xlang_xtp.h"

typedef struct XtpSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XtpSample;

void xtpSampleHeap(XtpSample* sample);
int xtpReference(size_t count, int scenario, XtpSample* sample);

#endif
