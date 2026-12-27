#ifndef XL6_XHTTP_REQUEST_FIELDS_REFERENCE_H
#define XL6_XHTTP_REQUEST_FIELDS_REFERENCE_H

#include "xlang_xhttp_request.h"

typedef struct RequestFieldsHeap {
    uint64 Allocations;
    uint64 Reallocations;
} RequestFieldsHeap;

void requestFieldsHeap(RequestFieldsHeap* output);
double requestFieldsRun(xhttprequest* request, int scenario, size_t count);
#endif
