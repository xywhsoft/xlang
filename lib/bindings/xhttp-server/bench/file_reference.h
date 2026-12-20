#ifndef XL6_HTTP_FILE_REFERENCE_H
#define XL6_HTTP_FILE_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct FileHeap {
    uint64 Allocations;
    uint64 Reallocations;
} FileHeap;

void fileBenchHeap(FileHeap*);
bool fileBenchRead(xhttpstaticfile*, int, int);

#endif
