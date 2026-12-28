#ifndef XL6_XHTTP_APPEND_REFERENCE_H
#define XL6_XHTTP_APPEND_REFERENCE_H

#include "xlang_xhttp_query_params.h"

typedef struct AppendHeap {
    uint64 Allocations;
    uint64 Reallocations;
} AppendHeap;

void appendHeap(AppendHeap* output);
bool appendReference(xqueryparams* params, bool malformed, size_t count);

#endif
