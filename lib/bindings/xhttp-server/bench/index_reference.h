#ifndef XL6_HTTP_INDEX_REFERENCE_H
#define XL6_HTTP_INDEX_REFERENCE_H

#include "xlang_xhttp_server_runtime.h"

typedef struct IndexHeap {
    uint64 Allocations;
    uint64 Reallocations;
} IndexHeap;

void indexBenchHeap(IndexHeap*);
void* indexBenchOpen(void);
void indexBenchClose(void*);
bool indexBenchLifecycle(int);
bool indexBenchValidate(int);
bool indexBenchMiss(void*, int);
bool indexBenchLookup(void*, int);
bool indexBenchProbe(void*, int);
bool indexBenchCapture(void*, int);
bool indexBenchDispatch(void*, int);
bool indexBenchInto(void*, int, void*, size_t);
bool indexBenchMethods(void*, int);
bool indexBenchTemplate(int);
bool indexBenchInvalid(int);

#endif
