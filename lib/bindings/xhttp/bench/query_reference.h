#ifndef XL6_XHTTP_QUERY_REFERENCE_H
#define XL6_XHTTP_QUERY_REFERENCE_H

#include "xlang_xhttp_query_params.h"

typedef struct QueryHeap {
    uint64 Allocations;
    uint64 Reallocations;
} QueryHeap;

void queryHeap(QueryHeap*);
bool queryValueCheck(const void* output, size_t capacity, size_t size, size_t next);
bool queryValueReference(const xqueryparams* params, void* output, size_t capacity, size_t count);
bool queryIndexReference(const xqueryparams* params, size_t count);
bool queryFlagsReference(const xqueryparams* params, size_t count);
bool queryReference(const xqueryparams* params, bool snapshot, size_t count);

bool queryBufferCheck(const void* storage, size_t capacity, size_t nameSize,
    size_t valueSize, bool hasValue, size_t index);
bool queryBufferReference(const xqueryparams* params, bool snapshot,
    void* storage, size_t capacity, size_t count);
bool queryReuseReference(const xqueryparams* params, xqueryparams* scratch,
    void* storage, size_t capacity, size_t count);

#endif
