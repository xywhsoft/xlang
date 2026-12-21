#ifndef XL6_XHTTP_BODY_FILL_REFERENCE_H
#define XL6_XHTTP_BODY_FILL_REFERENCE_H

#include "xlang_xhttp_body_stream.h"

typedef struct BodyFillHeap {
    uint64 Allocations;
    uint64 Reallocations;
} BodyFillHeap;

void bodyFillHeap(BodyFillHeap* output);
double bodyFillRun(xhttpbodystream* stream, int scenario, size_t count);
#endif
