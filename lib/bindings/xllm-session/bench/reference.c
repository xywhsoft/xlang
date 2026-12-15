#include "reference.h"
#include <string.h>

void xllm_sessionSampleHeap(XllmSessionSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSessionSample){0, stats.AllocCount, stats.ReallocCount};
}

int xllm_sessionReference(size_t count, int scenario, XllmSessionSample* sample)
{
    XllmSessionSample before;
    xllm_sessionSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xrtUtf8Count(xrtStrView(xllmSessionStateName(XLLM_SESSION_STATE_MODEL_IN_FLIGHT))) == 15;
        else if (scenario == 1) ok = xllmSessionComputeSafetyReserve(300000) == 9000;
        else if (scenario == 2) ok = xllmSessionComputeOutputReserve(120000, 8192) == 8192;
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xllm_sessionSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
