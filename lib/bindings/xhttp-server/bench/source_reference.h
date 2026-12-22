#ifndef XL6_HTTP_SOURCE_REFERENCE_H
#define XL6_HTTP_SOURCE_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct SourceSample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
} SourceSample;

void sourceSample(SourceSample*);
void sourceRead(const char*, bool, int, SourceSample*, SourceSample*);
#endif
