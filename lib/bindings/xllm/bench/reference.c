#include "reference.h"
#include <string.h>

void xllmSampleHeap(XllmSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSample){0, stats.AllocCount, stats.ReallocCount};
}

static int profileReference(size_t count, int scenario, XllmSample* sample)
{
    const char* key = "glm-5.2";
    const xllm_model_profile* builtin = NULL;
    xllm_model_profile custom;
    xllm_error issue;
    xllm_request request;
    if (scenario >= 30) {
        builtin = xllmModelProfileBuiltin(key);
        if (!builtin) return 0;
        xllmRequestInit(&request);
        xllmErrorInit(&issue);
        xllmModelProfileInit(&custom);
        custom.uContextWindowTokens = builtin->uContextWindowTokens;
        custom.uMaxInputTokens = builtin->uMaxInputTokens;
        custom.uMaxOutputTokens = builtin->uMaxOutputTokens;
        custom.uCapabilities = builtin->uCapabilities;
        if (scenario >= 34) {
            request.uMaxOutputTokens = 131073;
            if (xllmModelProfileValidateRequest(builtin, &request, &issue)) {
                xllmRequestUnit(&request);
                return 0;
            }
        }
    }
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        bool ok = false;
        if (scenario == 27) {
            xllmModelProfileInit(&custom);
            ok = custom.eWindowMode == XLLM_WINDOW_SHARED_CONTEXT;
        } else if (scenario == 28) {
            xllmErrorInit(&issue);
            ok = issue.eCode == XLLM_ERROR_NONE;
        } else if (scenario == 29) {
            const xllm_model_profile* found = xllmModelProfileBuiltin(key);
            ok = found && found->uMaxOutputTokens == 131072;
        } else if (scenario == 30) ok = xllmModelProfileSupports(builtin, XLLM_CAP_TEXT_OUT);
        else if (scenario == 31) ok = xllmModelProfileValidate(builtin, NULL);
        else if (scenario == 32) ok = xllmModelProfileValidateRequest(builtin, &request, NULL);
        else if (scenario == 33) ok = xllmModelProfileValidateRequest(builtin, &request, &issue);
        else if (scenario == 34) ok = !xllmModelProfileValidateRequest(builtin, &request, &issue);
        else if (scenario == 35) ok = xrtUtf8Count(xrtStrView(issue.sMessage)) == 46;
        else if (scenario == 36) ok = issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
        else if (scenario == 37) ok = !xllmErrorRetryable(&issue);
        else if (scenario == 38) {
            /* The original C record borrows both pointers from live literals. */
            custom.sId = "glm-5.2-coding";
            custom.sModel = key;
            ok = xllmModelProfileValidate(&custom, NULL);
        } else if (scenario == 39) {
            xllmErrorInit(&issue);
            ok = issue.eCode == XLLM_ERROR_NONE;
        } else if (scenario == 40) ok = issue.tCause.eStage == XLLM_ERROR_STAGE_VALIDATE;
        else if (scenario == 41) ok = xrtUtf8Count(xrtStrView(builtin->sModel)) == 7;
        if (!ok) {
            if (scenario >= 30) xllmRequestUnit(&request);
            return 0;
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    if (scenario >= 30) xllmRequestUnit(&request);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return 1;
}

int xllmReference(size_t count, int scenario, XllmSample* sample)
{
    if (scenario >= 27) return profileReference(count, scenario, sample);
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
