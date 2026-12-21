#ifndef XL6_XLLM_REFERENCE_H
#define XL6_XLLM_REFERENCE_H

#include "xlang_xllm.h"

typedef struct XllmSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XllmSample;

void xllmSampleHeap(XllmSample* sample);
int xllmEngineReference(size_t count, bool invalid, xvalue* engine, XllmSample* sample);
int xllmTrustedReference(size_t count, bool invalid, xvalue* engine, xvalue* trust, XllmSample* sample);
int xllmReference(size_t count, int scenario, XllmSample* sample);
int xllmResponseReference(size_t count, int scenario, const char* url, XllmSample* sample);

#endif
