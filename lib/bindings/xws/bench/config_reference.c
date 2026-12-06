#include "config_reference.h"

void xwsBenchHeap(XwsBenchHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (XwsBenchHeap){heap.AllocCount, heap.ReallocCount};
}

int xwsBenchConfig(xstrview protocol, int64 iterations, XwsConfigBench* output)
{
    XwsBenchHeap before, after;
    uint64 checksum = 0;
    xwsBenchHeap(&before);
    const double start = xrtTimer();
    for (int64 index = 0; index < iterations; ++index) {
        xwsconnconfig config;
        xrtWsConnConfigInit(&config);
        config.Role = XWS_ROLE_CLIENT;
        config.MessageLimit = 65536;
        config.FrameLimit = 16384;
        config.Protocol = protocol;
        if (!xrtWsConnConfigValid(&config)) return 0;
        checksum += config.FrameLimit;
    }
    const double elapsed = xrtTimer() - start;
    xwsBenchHeap(&after);
    *output = (XwsConfigBench){elapsed, after.Allocations - before.Allocations,
        after.Reallocations - before.Reallocations, checksum};
    return 1;
}
