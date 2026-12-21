#ifndef XL6_XHTTP_REQUEST_TEXT_REFERENCE_H
#define XL6_XHTTP_REQUEST_TEXT_REFERENCE_H

#include "xlang_xhttp_request.h"

typedef struct RequestTextHeap {
    uint64 Allocations;
    uint64 Reallocations;
} RequestTextHeap;

void requestTextHeap(RequestTextHeap* output);
double requestTextRun(xhttprequest* request, int scenario, size_t count);
#endif
