#ifndef XL6_HTTP_COMPRESS_REFERENCE_H
#define XL6_HTTP_COMPRESS_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct CompressHeap {
    uint64 Allocations;
    uint64 Reallocations;
} CompressHeap;

void compressBenchHeap(CompressHeap*);
bool compressBenchRead(const xhttpacceptencoding*, const xhttpreply*, const xhttpreplycompressconfig*, int, int);

#endif
