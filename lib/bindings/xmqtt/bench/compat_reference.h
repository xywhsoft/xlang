#ifndef XL6_XMQTT_COMPAT_BENCH_H
#define XL6_XMQTT_COMPAT_BENCH_H
#include "xlang_xmqtt.h"

typedef struct CompatHeap {
    uint64 Allocations;
    uint64 Reallocations;
} CompatHeap;

void mqttCompatHeap(CompatHeap* out);
double mqttCompatRun(int scenario, size_t count);
#endif
