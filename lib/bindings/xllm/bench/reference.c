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
    xllm_message message;
    xllm_part part;
    const uint8_t data[] = {'A', 0, 'B'};
    if (scenario >= 9) {
        xllmMessageInit(&message, XLLM_ROLE_USER);
        xllmPartInit(&part, XLLM_PART_FILE);
        if (!xllmPartSetFileData(&part, data, sizeof data, "application/octet-stream") ||
            !(scenario == 12 ? xllmMessageAddPart(&message, &part) : xllmMessageSetContent(&message, "hello"))) {
            xllmPartUnit(&part);
            xllmMessageUnit(&message);
            return 0;
        }
    }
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
        else if (scenario == 6) {
            xllmPartInit(&part, XLLM_PART_IMAGE);
            ok = part.eKind == XLLM_PART_IMAGE;
            xllmPartUnit(&part);
        } else if (scenario == 7) {
            xllmMessageInit(&message, XLLM_ROLE_USER);
            ok = message.eRole == XLLM_ROLE_USER;
            xllmMessageUnit(&message);
        } else if (scenario == 8) {
            xllmMessageInit(&message, XLLM_ROLE_ASSISTANT);
            ok = xllmMessageAddToolCall(&message, "id", "local", NULL) && message.iToolCallCount == 1;
            xllmMessageUnit(&message);
        } else if (scenario == 9) ok = xllmEstimateMessageTokens(&message) == 14;
        else if (scenario == 10) ok = xllmMessageSetContent(&message, "hello");
        else if (scenario == 11) ok = message.sContent && xrtUtf8Count(xrtStrView(message.sContent)) == 5;
        else if (scenario == 12) ok = message.iPartCount && message.pParts[0].iDataSize == 3;
        else if (scenario == 13) ok = xllmMessageAddPart(&message, &part) && xllmMessageSetContent(&message, "hello");
        else if (scenario == 14) ok = xllmPartSetFileData(&part, data, sizeof data, "application/octet-stream");
        else if (scenario == 15) ok = xllmMessageSetNative(&message, "{\"a\":1}");
        else if (scenario == 16) ok = message.eRole == XLLM_ROLE_USER;
        if (!ok) {
            if (scenario >= 9) {
                xllmPartUnit(&part);
                xllmMessageUnit(&message);
            }
            return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    if (scenario >= 9) {
        xllmPartUnit(&part);
        xllmMessageUnit(&message);
    }
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
