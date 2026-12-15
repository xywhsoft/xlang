#include "reference.h"
#include <string.h>

void xworkSampleHeap(XworkSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XworkSample){0, stats.AllocCount, stats.ReallocCount};
}

int xworkReference(size_t count, int scenario, XworkSample* sample)
{
    XworkSample before;
    xworkSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xrtUtf8Count(xrtStrView(xworkErrorCodeName(XWORK_ERROR_TIMEOUT))) == 7;
        else if (scenario == 1) {
            xwork_runtime_config config;
            xworkRuntimeConfigInit(&config);
            ok = config.uMaxTasks == 64 && config.iMaxRetainedEventBytes == 8388608;
        }
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xworkSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
