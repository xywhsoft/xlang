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
    xllm_request request;
    if (scenario >= 18) {
        xllmRequestInit(&request);
        xllmMessageInit(&message, XLLM_ROLE_USER);
        xllmPartInit(&part, XLLM_PART_FILE);
        bool prepared = xllmPartSetFileData(&part, data, sizeof data, "application/octet-stream") &&
                        xllmMessageAddPart(&message, &part) &&
                        (scenario != 25 || xllmRequestAddTool(&request, "local", "offline", NULL, true));
        xllmPartUnit(&part);
        if (!prepared) {
            xllmMessageUnit(&message);
            xllmRequestUnit(&request);
            return 0;
        }
    } else if (scenario >= 9 && scenario <= 16) {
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
        else if (scenario == 17) {
            xllmRequestInit(&request);
            ok = request.bStream;
            xllmRequestUnit(&request);
        } else if (scenario == 18) {
            xllmRequestSetTimeout(&request, 250);
            xllmRequestSetDeadline(&request, 1234);
            ok = request.iTimeout == -1;
        } else if (scenario == 19) {
            request.uMaxOutputTokens = 256;
            ok = request.uMaxOutputTokens == 256;
        } else if (scenario == 20) ok = xllmRequestSetModel(&request, "local");
        else if (scenario == 21) ok = xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hello");
        else if (scenario == 22) ok = xllmRequestAddMessage(&request, &message);
        else if (scenario == 23) ok = xllmRequestAddTool(&request, "local", "offline", NULL, true);
        else if (scenario == 24) ok = xllmRequestSetToolChoice(&request, XLLM_TOOL_CHOICE_NAMED, "local");
        else if (scenario == 25) ok = request.iToolCount && request.pTools[0].sName &&
                                     xrtUtf8Count(xrtStrView(request.pTools[0].sName)) == 5;
        else if (scenario == 26) ok = xllmRequestAddToolResult(&request, "id", "hello");
        if (!ok) {
            if (scenario >= 18) {
                xllmMessageUnit(&message);
                xllmRequestUnit(&request);
            } else if (scenario >= 9 && scenario <= 16) {
                xllmPartUnit(&part);
                xllmMessageUnit(&message);
            }
            return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    if (scenario >= 18) {
        xllmMessageUnit(&message);
        xllmRequestUnit(&request);
    } else if (scenario >= 9 && scenario <= 16) {
        xllmPartUnit(&part);
        xllmMessageUnit(&message);
    }
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}
