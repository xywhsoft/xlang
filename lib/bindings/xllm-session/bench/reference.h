#ifndef XL6_XLLM_SESSION_REFERENCE_H
#define XL6_XLLM_SESSION_REFERENCE_H

#include "xlang_xllm_session.h"

typedef struct XllmSessionSample {
    double Elapsed;
    uint64 Allocations;
    uint64 Reallocations;
} XllmSessionSample;

void xllm_sessionSampleHeap(XllmSessionSample* sample);
int xllm_sessionReference(size_t count, int scenario, XllmSessionSample* sample);
int xllm_sessionResponseReference(size_t count, const xllm_response* response, XllmSessionSample* sample);

#endif
