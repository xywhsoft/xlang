#ifndef XL6_HTTP_MOUNT_REFERENCE_H
#define XL6_HTTP_MOUNT_REFERENCE_H
#include "xlang_xhttp_server_runtime.h"

typedef struct MountHeap {
    uint64 Allocations;
    uint64 Reallocations;
} MountHeap;

void mountBenchHeap(MountHeap*);
bool mountBenchDefaults(int);
bool mountBenchRead(xfuture*, int, int);

#endif
