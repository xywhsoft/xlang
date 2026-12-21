#ifndef XL6_XHTTP_BODY_TEXT_REFERENCE_H
#define XL6_XHTTP_BODY_TEXT_REFERENCE_H

#include "xlang_xhttp_body.h"

typedef struct BodyTextHeap {
    uint64 Allocations;
    uint64 Reallocations;
} BodyTextHeap;

void bodyTextHeap(BodyTextHeap* output);
double bodyTextRun(xbuffer* builder, int scenario, size_t count);
#endif
