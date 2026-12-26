#include "result_reference.h"
#include <string.h>

void resultSampleHeap(ResultSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (ResultSample){0, stats.AllocCount, stats.ReallocCount};
}

/* Handwritten C can put one attachment on the stack. Keep this baseline
 * even when a fresh language owner is more expensive. */
static void prepare(xllm_session_result_ref* info, xllm_session_asset* asset)
{
    static const char digest[] = "2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824";
    memset(info, 0, sizeof(*info));
    info->iAssetCount = 1;
    info->pAssets = asset;
    memcpy(asset->sKey, "file.txt", sizeof("file.txt"));
    memcpy(asset->sSha256, digest, sizeof(digest));
    asset->uBytes = 5;
}

static bool append(xllm_session* writer, uint64_t turn, uint64_t boundary,
                   const xllm_session_result_ref* info, xllm_error* error)
{
    return xllmSessionAddReference(writer, turn, "note", "hello", info) &&
           xllmSessionTruncateAfter(writer, boundary, error);
}

int resultReference(size_t count, int scenario, ResultSample* sample)
{
    xllm_error error;
    xllm_session* writer = xllmSessionCreate(NULL, &error);
    if (!writer) return 0;
    xllm_session_asset asset = {0};
    xllm_session_result_ref info;
    prepare(&info, &asset);
    uint64_t turn = xllmSessionBeginTurn(writer);
    bool ok = turn && xllmSessionAddText(writer, turn, XLLM_ROLE_USER, "read", 0);
    uint64_t boundary = xllmSessionLastSequence(writer);
    if (ok && scenario <= 1)
        ok = xllmSessionAddReference(writer, turn, "note", "hello", &info);
    xllm_usage usage = {.uReported = XLLM_USAGE_INPUT | XLLM_USAGE_OUTPUT,
                       .uInputTokens = 120, .uOutputTokens = 8};
    ResultSample before;
    resultSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario <= 1) {
            xllm_session_entry_view entry = {.iSize = sizeof(entry)};
            ok = xllmSessionEntryAt(writer, 1, &entry) && entry.pResultRef;
            if (ok && scenario == 1)
                ok = entry.pResultRef->iAssetCount > 0 && entry.pResultRef->pAssets[0].uBytes == 5;
        } else if (scenario == 2) {
            ok = xllmSessionRecordUsage(writer, &usage);
        } else if (scenario == 3 || scenario == 4) {
            if (scenario == 4) prepare(&info, &asset);
            ok = append(writer, turn, boundary, &info, &error);
        } else if (scenario == 5 || scenario == 6) {
            xllm_session_asset localAsset = {0};
            xllm_session_result_ref local;
            prepare(&local, &localAsset);
            ok = append(writer, turn, boundary, &local, &error);
        } else {
            ok = false;
        }
    }
    double elapsed = xrtTimer() - start;
    resultSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    ok = ok && xllmSessionEntryCount(writer) == (scenario <= 1 ? 2 : 1);
    xllmSessionDestroy(writer);
    return ok;
}
