#ifndef XLANG_XHTTP_FORM_INDEX_REFERENCE_H
#define XLANG_XHTTP_FORM_INDEX_REFERENCE_H

#include "xlang_xhttp_form.h"

typedef struct FormIndexHeap {
    uint64 Allocations;
    uint64 Reallocations;
} FormIndexHeap;

void formIndexHeap(FormIndexHeap* output);
bool formIndexReset(void* data, size_t size);
bool formIndexReference(void* data, size_t size, size_t count, bool measure);
#endif
