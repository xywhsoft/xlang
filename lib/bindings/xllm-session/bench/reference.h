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

int xllm_sessionStorageReference(size_t count, int scenario, const char* filename, const char* journal,
                                  const char* destination, const void* state, size_t stateSize,
                                  const void* tail, size_t tailSize, XllmSessionSample* sample);

int xllm_sessionDriverReference(size_t count, int scenario, const char* url, XllmSessionSample* sample);

int xllm_sessionRunReference(size_t count, int scenario, const char* url, XllmSessionSample* sample);

int xllm_sessionHooksReference(size_t count, int scenario, XllmSessionSample* sample);

int xllm_sessionStrategyReference(size_t count, int scenario, XllmSessionSample* sample);

int xllm_sessionTestReference(size_t count, int scenario, const char* url, XllmSessionSample* sample);

#endif
