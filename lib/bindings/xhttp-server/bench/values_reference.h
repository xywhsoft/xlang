#ifndef XL6_HTTP_VALUES_REFERENCE_H
#define XL6_HTTP_VALUES_REFERENCE_H

#include "xlang_xhttp_server_runtime.h"

typedef struct ValuesHeap {
    uint64 Allocations;
    uint64 Reallocations;
} ValuesHeap;

void valuesBenchHeap(ValuesHeap*);
void* valuesBenchOpen(void);
void valuesBenchClose(void*);
bool valuesBenchRun(void*, int, bool);

#endif
