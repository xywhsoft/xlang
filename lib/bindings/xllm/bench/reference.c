#include "reference.h"
#include <string.h>

void xllmSampleHeap(XllmSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSample){0, stats.AllocCount, stats.ReallocCount};
}

int xllmReference(size_t count, int scenario, XllmSample* sample)
{
    const char text[] = "hello中文";
    char longer[1025];
    memset(longer, 'a', 1024);
    longer[1024] = 0;
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 0) ok = xllmEstimateTextTokens(text) == 4;
        else if (scenario == 1) ok = xllmEstimateTextTokens(longer) == 256;
        else if (scenario == 2) ok = xrtUtf8Count(xrtStrView(xllmErrorCodeName(XLLM_ERROR_PARSE))) == 5;
        else if (scenario == 3) ok = xrtUtf8Count(xrtStrView(xllmErrorDomainName(XLLM_ERROR_DOMAIN_PARSER))) == 11;
        else if (scenario == 4) ok = xrtUtf8Count(xrtStrView(xllmErrorStageName(XLLM_ERROR_STAGE_PARSE))) == 5;
        else if (scenario == 5) ok = xrtUtf8Count(xrtStrView(xllmFinishReasonName(XLLM_FINISH_LENGTH))) == 6;
        if (!ok) return 0;
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
