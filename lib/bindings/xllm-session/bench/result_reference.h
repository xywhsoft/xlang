#ifndef XL6_XLLM_RESULT_REFERENCE_H
#define XL6_XLLM_RESULT_REFERENCE_H

#include "xlang_xllm_session.h"

typedef struct ResultSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} ResultSample;

void resultSampleHeap(ResultSample* sample);
int resultReference(size_t count, int scenario, ResultSample* sample);

#endif
