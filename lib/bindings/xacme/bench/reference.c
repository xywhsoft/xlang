#include "reference.h"
#include <string.h>

void xacmeSampleHeap(XacmeSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XacmeSample){0, stats.AllocCount, stats.ReallocCount};
}

int xacmeReference(size_t count, int scenario, XacmeSample* sample)
{
    XacmeSample before;
    xacmeSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xrtAcmeDnsProviderCount() == 5;
        else if (scenario == 1) {
            const char* name = xrtAcmeDnsProviderId(2);
            ok = name && xrtUtf8Count(xrtStrView(name)) == 7;
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xacmeSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
