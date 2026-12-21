#ifndef XL6_XHTTP_URL_REFERENCE_H
#define XL6_XHTTP_URL_REFERENCE_H

#include "xlang_xhttp_url.h"

typedef struct UrlHeap {
    uint64 Allocations;
    uint64 Reallocations;
} UrlHeap;

void urlHeap(UrlHeap*);
bool urlCheckState(void);
bool urlReference(xstrview input, size_t count);

#endif
