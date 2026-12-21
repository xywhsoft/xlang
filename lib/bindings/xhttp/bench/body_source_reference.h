#ifndef XL6_XHTTP_BODY_SOURCE_REFERENCE_H
#define XL6_XHTTP_BODY_SOURCE_REFERENCE_H

#include "xlang_xhttp_body.h"

typedef struct BodySourceSample {
    double Seconds;
    uint64 Allocations;
    uint64 Reallocations;
} BodySourceSample;

void bodySourceSample(BodySourceSample*);
int bodySourceRun(const xvalue*, int, size_t, BodySourceSample*);
#endif
