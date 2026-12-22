#ifndef XL6_XHTTP_FORM_INFO_REFERENCE_H
#define XL6_XHTTP_FORM_INFO_REFERENCE_H

#include "xlang_xhttp_form_data.h"

typedef struct PartHeap {
    uint64 Allocations;
    uint64 Reallocations;
} PartHeap;

void partHeap(PartHeap*);
bool uploadReference(const xformdata*, size_t);

#endif
