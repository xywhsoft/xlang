#include "reference.h"
#include <string.h>
#include <stdlib.h>
#include <xl_foreign_net.h>
#include <__xl_runtime/xl6_x509_store_internal.h>

void xllmSampleHeap(XllmSample* sample)
{
    xmemdebugsnapshot stats;
    xrtMemDebugSnapshot(&stats);
    *sample = (XllmSample){0, stats.AllocCount, stats.ReallocCount};
}

typedef struct XllmEngineTrial {
    size_t count;
    bool invalid;
    XllmSample* sample;
    xx509store* trust;
} XllmEngineTrial;

/* Visit the managed engine once outside the native timing loop. Pin it
 * for each client so the C baseline has the same lifetime contract. */
static bool engineReference(xnetengine* engine, const struct xtlsclientconfig* tls, void* data)
{
    (void)tls;
    XllmEngineTrial* trial = data;
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = trial->invalid ? "" : (trial->trust ? "https://localhost:8443/v1" : "http://127.0.0.1:1/v1");
    config.pX509Store = trial->trust;
    config.sModel = "local";
    config.sUserAgent = "xllm/3.0";
    config.sReasoningEffort = NULL;
    config.pNetEngine = engine;
    xllm_error issue;
    xllmErrorInit(&issue);
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < trial->count; ++i) {
        if (xrtNetEngineCurrent(engine) || !xrtNetEnginePin(engine)) return false;
        xllm_client* client = xllmClientCreate(&config, &issue);
        bool ok = trial->invalid ? (!client && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT) : client != NULL;
        if (client) xllmClientDestroy(client);
        if (!xrtNetEngineUnpin(engine) || !ok) return false;
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(trial->sample);
    trial->sample->Elapsed = elapsed;
    trial->sample->Allocations -= before.Allocations;
    trial->sample->Reallocations -= before.Reallocations;
    return true;
}

int xllmEngineReference(size_t count, bool invalid, xvalue* engine, XllmSample* sample)
{
    XllmEngineTrial trial = {count, invalid, sample, NULL};
    return xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")), NULL,
                                     engineReference, &trial);
}

/* The caller owns this immutable store for the entire native loop. */
int xllmTrustedReference(size_t count, bool invalid, xvalue* engine, xvalue* trust, XllmSample* sample)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(trust, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6X509StoreSnapshotHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return 0;
    const XL6_X509StoreVersionV1* version = access.raw;
    XllmEngineTrial trial = {count, invalid, sample, version->value};
    bool ok = xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, XRT_STR_LITERAL("handle")),
                                        NULL, engineReference, &trial);
    return xl6NativeHandleAccessEndV1(&access) && ok;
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

static int clientReference(size_t count, int scenario, XllmSample* sample)
{
    const char* url = "http://127.0.0.1:1/v1";
    const xllm_model_profile* fixed = xllmModelProfileBuiltin("glm-5");
    if (!fixed) return 0;
    xllm_client_config config;
    xllm_error issue;
    xllmClientConfigInit(&config);
    xllmErrorInit(&issue);
    config.sBaseUrl = scenario == 43 ? "" : url;
    if (scenario == 44 || scenario == 49 || scenario == 51) config.pModelProfile = fixed;
    else config.sModel = "local";
    if (scenario == 46) config.eProvider = XLLM_PROVIDER_GLM;
    xllm_client* client = NULL;
    xllm_model_profile snapshot;
    xllm_request request;
    if (scenario >= 44 && scenario <= 49) {
        xllmModelProfileInit(&snapshot);
        xllmRequestInit(&request);
        if (scenario == 49) request.uMaxOutputTokens = 131073;
        if (!xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hello") ||
            !(client = xllmClientCreate(&config, &issue))) {
            xllmRequestUnit(&request);
            return 0;
        }
    }
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 42) {
            xllm_client_config local;
            xllmClientConfigInit(&local);
            ok = local.uTimeoutMs == 1800000;
        } else if (scenario == 43 || scenario >= 50) {
            xllm_client* trial = xllmClientCreate(&config, &issue);
            ok = scenario == 43 ? (!trial && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT) : trial != NULL;
            if (trial) xllmClientDestroy(trial);
        } else if (scenario == 44) {
            ok = xllmClientGetModelProfile(client, &snapshot) && snapshot.uMaxOutputTokens == 131072;
        } else if (scenario == 45) ok = !xllmClientGetModelProfile(client, &snapshot);
        else if (scenario == 46) ok = xllmClientSetModelProfile(client, fixed, &issue);
        else {
            char* json = xllmClientBuildRequestJson(client, &request, &issue);
            if (scenario == 49) ok = !json && issue.eCode == XLLM_ERROR_INVALID_ARGUMENT;
            else if (scenario == 48) {
                const char* alias = json;
                ok = alias && xrtUtf8Count(xrtStrView(alias)) == 151 && xrtUtf8Count(xrtStrView(json)) == 151;
            } else ok = json && xrtUtf8Count(xrtStrView(json)) == 151;
            if (json) xllmFree(json);
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    if (client) {
        xllmClientDestroy(client);
        xllmRequestUnit(&request);
    }
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static int historyReference(size_t count, int scenario, XllmSample* sample)
{
    xllm_history* history = xllmHistoryCreate();
    if (!history) return 0;
    xllm_message message;
    xllmMessageInit(&message, XLLM_ROLE_USER);
    xllm_part part;
    xllmPartInit(&part, XLLM_PART_FILE);
    const uint8_t data[] = {'A', 0, 'B'};
    bool ok = xllmPartSetFileData(&part, data, sizeof data, "application/octet-stream") &&
              xllmMessageAddPart(&message, &part);
    xllmPartUnit(&part);
    const char* hello = "hello";
    const char* callId = "id";
    const char* answer = "yes";
    if (ok && scenario >= 65 && scenario <= 70) {
        ok = xllmHistoryAddText(history, XLLM_ROLE_USER, "hello") && xllmHistoryAdd(history, &message);
    }
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 61) {
            xllm_history* item = xllmHistoryCreate();
            ok = item != NULL;
            xllmHistoryDestroy(item);
        } else if (scenario == 62) {
            ok = xllmHistoryAddText(history, XLLM_ROLE_USER, "hello") && xllmHistoryRemove(history, 0, 1);
        } else if (scenario == 63) {
            ok = xllmHistoryAdd(history, &message) && xllmHistoryRemove(history, 0, 1);
        } else if (scenario == 64) {
            ok = xllmHistoryAddToolResult(history, "id", "yes") && xllmHistoryRemove(history, 0, 1);
        } else if (scenario == 65) ok = xllmHistoryCount(history) == 2;
        else if (scenario == 66) ok = xllmHistoryAt(history, 2) == NULL;
        else if (scenario == 67) {
            const xllm_message* item = xllmHistoryAt(history, 0);
            ok = item && item->eRole == XLLM_ROLE_USER;
        } else if (scenario == 68) {
            const xllm_message* item = xllmHistoryAt(history, 0);
            ok = item && item->sContent && xrtUtf8Count(xrtStrView(item->sContent)) == 5;
        } else if (scenario == 69) {
            const xllm_message* item = xllmHistoryAt(history, 1);
            ok = item && item->iPartCount && item->pParts[0].iDataSize == 3 && item->pParts[0].pData[1] == 0;
        } else if (scenario == 70) {
            xllm_request request;
            xllmRequestInit(&request);
            ok = xllmHistoryAppendInto(history, &request) && request.iMessageCount == 2;
            xllmRequestUnit(&request);
        } else if (scenario == 72) {
            ok = xllmHistoryAddText(history, XLLM_ROLE_USER, hello) && xllmHistoryRemove(history, 0, 1);
        } else if (scenario == 73) {
            ok = xllmHistoryAddToolResult(history, callId, answer) && xllmHistoryRemove(history, 0, 1);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    xllmMessageUnit(&message);
    xllmHistoryDestroy(history);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

static int viewReference(size_t count, int scenario, XllmSample* sample)
{
    uint8_t data[4096];
    for (size_t i = 0; i < sizeof data; ++i) data[i] = (uint8_t)"0123456789abcdef"[i % 16];
    xllm_part part;
    xllm_message original, moving;
    xllm_request builder, tools;
    xllmPartInit(&part, XLLM_PART_FILE);
    xllmMessageInit(&original, XLLM_ROLE_USER);
    xllmMessageInit(&moving, XLLM_ROLE_USER);
    xllmRequestInit(&builder);
    xllmRequestInit(&tools);
    bool ok = xllmPartSetFileData(&part, data, sizeof data, "application/octet-stream") &&
              xllmMessageAddPart(&original, &part) && xllmMessageAddPart(&moving, &part) &&
              xllmRequestAddTool(&tools, "sum", "add", NULL, true);
    xllm_message message = moving;
    xllmMessageInit(&moving, XLLM_ROLE_USER);
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 81) {
            ok = xllmMessageAddPart(&moving, &part);
            xllm_message owned = moving;
            xllmMessageInit(&moving, owned.eRole);
            xllmMessageUnit(&owned);
        } else if (scenario == 82) {
            ok = xllmRequestAddTool(&builder, "sum", "add", NULL, true);
            xllm_request owned;
            xllmRequestInit(&owned);
            owned.pTools = builder.pTools;
            owned.iToolCap = owned.iToolCount = builder.iToolCount;
            builder.pTools = NULL;
            builder.iToolCap = builder.iToolCount = 0;
            xllmRequestUnit(&owned);
        } else if (scenario == 85 || scenario == 86) {
            ok = xllmRequestSetToolsView(&builder, tools.pTools, tools.iToolCount);
            if (ok && scenario == 86) ok = xllmRequestSetToolsView(&builder, NULL, 0);
        } else {
            xllm_request request;
            xllmRequestInit(&request);
            if (scenario == 83) ok = xllmRequestAddMessage(&request, &original);
            else if (scenario == 84) ok = xllmRequestAddMessageView(&request, &message);
            else if (scenario == 87) {
                for (int j = 0; j < 9 && ok; ++j) ok = xllmRequestAddMessage(&request, &original);
            } else if (scenario == 88) {
                for (int j = 0; j < 9 && ok; ++j) ok = xllmRequestAddMessageView(&request, &message);
            } else if (scenario == 89) {
                ok = xllmRequestAddMessageView(&request, &message) &&
                     xllmRequestSetToolsView(&request, tools.pTools, tools.iToolCount);
            } else ok = false;
            xllmRequestUnit(&request);
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    xllmRequestUnit(&builder);
    xllmRequestUnit(&tools);
    xllmMessageUnit(&message);
    xllmMessageUnit(&moving);
    xllmMessageUnit(&original);
    xllmPartUnit(&part);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

/* The deployed XLLM provider uses plain malloc/free, as does its
 * agent_loop example. The separate instrumented comparison uses the
 * provider's test allocator in place of these two malloc calls. */
static bool modelReject(xllm_client* client, xllm_request* request, void* data)
{
    (void)client;
    (void)request;
    (void)data;
    return false;
}

static bool modelChange(xllm_client* client, xllm_request* request, void* data)
{
    (void)client;
    (void)data;
    return xllmRequestSetModel(request, "changed");
}

static bool modelInspect(xllm_client* client, xllm_wire* wire, void* data)
{
    (void)client;
    (void)data;
    return wire->iBodySize == 0 && wire->sBody != NULL;
}

static bool modelRetry(xllm_client* client, const xllm_diagnostics* diag, uint32_t next, void* data)
{
    (void)client;
    (void)diag;
    (void)data;
    return next == 2;
}

static bool modelKeep(xllm_client* client, xllm_tool_call* tool, uint32_t index, void* data)
{
    (void)client;
    (void)tool;
    (void)data;
    return index != 0;
}

static bool modelFinish(xllm_client* client, xllm_response* reply, void* data)
{
    (void)client;
    (void)data;
    char* copy = malloc(sizeof("changed"));
    if (!copy) return false;
    memcpy(copy, "changed", sizeof("changed"));
    xllmFree(reply->sContent);
    reply->sContent = copy;
    return true;
}

static bool modelBody(xllm_wire* wire, const char* body, size_t size)
{
    if (wire->sBody) return false;
    wire->sBody = malloc(size);
    if (!wire->sBody) return false;
    memcpy(wire->sBody, body, size);
    wire->iBodySize = size - 1;
    return true;
}

static bool modelReply(xllm_client* client, xllm_wire* wire, void* data)
{
    (void)client;
    (void)data;
    static const char body[] = "{\"id\":\"r1\",\"model\":\"local\",\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"welcome\"},\"finish_reason\":\"stop\",\"index\":0}],\"usage\":{\"prompt_tokens\":3,\"completion_tokens\":2,\"total_tokens\":5}}";
    return modelBody(wire, body, sizeof(body));
}

static bool modelTools(xllm_client* client, xllm_wire* wire, void* data)
{
    (void)client;
    (void)data;
    static const char body[] = "{\"id\":\"tc\",\"model\":\"local\",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\"plan\",\"tool_calls\":[{\"id\":\"id0\",\"type\":\"function\",\"function\":{\"name\":\"one\",\"arguments\":\"{}\"}},{\"id\":\"id1\",\"type\":\"function\",\"function\":{\"name\":\"two\",\"arguments\":\"{}\"}}]},\"finish_reason\":\"tool_calls\"}]}";
    return modelBody(wire, body, sizeof(body));
}

static bool modelReset(xllm_client* client, xllm_request* request, void* data)
{
    (void)request;
    (void)data;
    xllmClientSetHooks(client, NULL);
    return true;
}

static int hooksReference(size_t count, int scenario, XllmSample* sample)
{
    xllm_client_config config;
    xllm_error issue;
    xllmClientConfigInit(&config);
    xllmErrorInit(&issue);
    config.sBaseUrl = "http://127.0.0.1:1/v1";
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    xllm_client* client = xllmClientCreate(&config, &issue);
    if (!client) return 0;
    xllm_request request;
    xllmRequestInit(&request);
    request.bStream = false;
    bool ok = xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hi");
    xllm_hooks hooks = {.pOnResponseBody = modelReply};
    if (scenario == 92) {
        hooks.pOnRequest = modelReject;
        hooks.pOnRequestBody = modelInspect;
        hooks.pOnRetry = modelRetry;
        hooks.pOnToolCall = modelKeep;
        hooks.pOnResponse = modelFinish;
    } else if (scenario == 93) hooks = (xllm_hooks){.pOnRequest = modelReject};
    else if (scenario == 94) hooks = (xllm_hooks){.pOnRequestBody = modelInspect};
    else if (scenario == 95) hooks = (xllm_hooks){.pOnResponseBody = modelInspect};
    else if (scenario == 98) hooks = (xllm_hooks){.pOnResponseBody = modelTools, .pOnToolCall = modelKeep};
    else if (scenario == 99) {
        hooks.pOnRequest = modelChange;
        hooks.pOnResponse = modelFinish;
    } else if (scenario == 101) hooks.pOnRequest = modelReset;
    if (scenario >= 93 && scenario <= 99) request.pHooks = &hooks;
    if (scenario == 100) xllmClientSetHooks(client, &hooks);
    /* Keep both borrowed pointer writes in the measured loop. */
    const xllm_hooks* volatile* slot = &request.pHooks;
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 90 || scenario == 92) {
            *slot = &hooks;
            *slot = NULL;
        } else if (scenario == 91) {
            xllmClientSetHooks(client, &hooks);
            xllmClientSetHooks(client, NULL);
        } else {
            if (scenario == 101) xllmClientSetHooks(client, &hooks);
            xllm_response* output = NULL;
            xllm_result result;
            if (scenario == 97) {
                xllm_call* call = xllmClientStart(client, &request, NULL, &issue);
                if (!call) { ok = false; break; }
                result = xllmCallWait(call, &output, &issue);
                xllmCallDestroy(call);
            } else result = xllmClientComplete(client, &request, NULL, &output, &issue);
            if (scenario <= 95) ok = result == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_HOOK;
            else ok = result == XLLM_RESULT_OK;
            xllmResponseDestroy(output);
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xllmRequestUnit(&request);
    xllmClientDestroy(client);
    return ok;
}

static bool acceptEvent(void* data, const xllm_event* event)
{
    (void)data;
    (void)event;
    return true;
}

static bool eventLength(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_TEXT_DELTA || event->as.tText.iLen == 7;
}

static bool eventText(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_TEXT_DELTA ||
           (event->as.tText.iLen == 7 && !memcmp(event->as.tText.sData, "welcome", 7));
}

static bool eventUsage(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_USAGE || event->as.tUsage.uTotalTokens == 5;
}

static bool eventTools(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_TOOL_CALL_DELTA ||
           (event->as.tToolCall.sArgumentsDelta && !strcmp(event->as.tToolCall.sArgumentsDelta, "{}"));
}

static bool cancelDelta(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_TEXT_DELTA;
}

static bool cancelDone(void* data, const xllm_event* event)
{
    (void)data;
    return event->eKind != XLLM_EVENT_RESPONSE_DONE;
}

static int eventsReference(size_t count, int scenario, XllmSample* sample)
{
    xllm_client_config config;
    xllm_error issue;
    xllmClientConfigInit(&config);
    xllmErrorInit(&issue);
    config.sBaseUrl = "http://127.0.0.1:1/v1";
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    xllm_client* client = xllmClientCreate(&config, &issue);
    if (!client) return 0;
    xllm_request request;
    xllmRequestInit(&request);
    request.bStream = false;
    bool ok = xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hi");
    xllm_hooks hooks = {.pOnResponseBody = scenario == 106 ? modelTools : modelReply};
    request.pHooks = &hooks;
    const xllm_event_fn handlers[] = {acceptEvent, eventLength, eventText, eventUsage, eventTools,
                                      acceptEvent, cancelDelta, cancelDone, acceptEvent};
    const xllm_stream_callbacks callbacks = {.OnEvent = handlers[scenario - 102]};
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xllm_response* output = NULL;
        if (scenario == 107 || scenario == 110) {
            xllm_call* call = xllmClientStart(client, &request, &callbacks, &issue);
            if (!call) { ok = false; break; }
            if (scenario == 107) {
                ok = xllmCallWait(call, &output, &issue) == XLLM_RESULT_OK;
                xllmResponseDestroy(output);
            }
            xllmCallDestroy(call);
        } else {
            xllm_result result = xllmClientComplete(client, &request, &callbacks, &output, &issue);
            if (scenario == 108) ok = result == XLLM_RESULT_ERROR && issue.eCode == XLLM_ERROR_CANCELLED;
            else if (scenario == 109) ok = result == XLLM_RESULT_CANCELLED && issue.eCode == XLLM_ERROR_CANCELLED;
            else ok = result == XLLM_RESULT_OK;
            xllmResponseDestroy(output);
        }
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    xllmRequestUnit(&request);
    xllmClientDestroy(client);
    return ok;
}

static int resetReference(size_t count, bool withText, XllmSample* sample)
{
    xllm_message message;
    bool ok = true;
    XllmSample before;
    xllmMessageInit(&message, XLLM_ROLE_USER);
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xllmMessageUnit(&message);
        xllmMessageInit(&message, XLLM_ROLE_ASSISTANT);
        ok = message.eRole == XLLM_ROLE_ASSISTANT;
        if (ok && withText) ok = xllmMessageSetContent(&message, "hello");
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    xllmMessageUnit(&message);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xllmReference(size_t count, int scenario, XllmSample* sample)
{
    if (scenario == 118 || scenario == 119) return resetReference(count, scenario == 119, sample);
    if (scenario >= 102) return eventsReference(count, scenario, sample);
    if (scenario >= 90) return hooksReference(count, scenario, sample);
    if (scenario >= 81) return viewReference(count, scenario, sample);
    if (scenario >= 61) return historyReference(count, scenario, sample);
    if (scenario >= 42) return clientReference(count, scenario, sample);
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

static int asyncReference(xllm_client* client, xllm_request* request, xllm_error* issue,
                          size_t count, int scenario, XllmSample* sample)
{
    xcancel* cancel = NULL;
    xllm_call* call = NULL;
    bool observe = scenario == 77 || scenario >= 111;
    xfuture* signal = NULL;
    bool ok = true;
    if (scenario == 74 || scenario == 75) {
        cancel = xrtCancelCreate();
        if (!cancel) return 0;
        if (scenario == 75) {
            xllmRequestSetCancel(request, cancel);
            ok = xrtCancelRequest(cancel);
        }
    } else if (scenario == 80) {
        request->uMaxOutputTokens = 131073;
    } else if (scenario != 76) {
        call = xllmClientStart(client, request, NULL, issue);
        if (!call) return 0;
        double deadline = xrtTimer() + 5.0;
        while (!xrtFutureDone(xllmCallFuture(call)) && xrtTimer() < deadline) xrtSleep(1);
        ok = xrtFutureDone(xllmCallFuture(call));
        if (ok && (scenario == 112 || scenario == 113)) {
            signal = xrtFutureRef(xllmCallFuture(call));
            ok = signal != NULL;
        }
        if (ok && !observe) {
            xllm_response* reply = NULL;
            ok = xllmCallWait(call, &reply, issue) == XLLM_RESULT_OK;
            xllmResponseDestroy(reply);
            if (ok && scenario == 79) ok = xllmCallCancel(call);
        }
    }
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        xllm_response* item = NULL;
        if (scenario == 74) {
            xllmRequestSetCancel(request, cancel);
            xllmRequestSetCancel(request, NULL);
        } else if (scenario == 75) {
            ok = xllmClientComplete(client, request, NULL, &item, issue) == XLLM_RESULT_CANCELLED &&
                 issue->eCode == XLLM_ERROR_CANCELLED;
            xllmResponseDestroy(item);
        } else if (scenario == 76 || scenario == 80) {
            xllm_call* pending = xllmClientStart(client, request, NULL, issue);
            if (scenario == 80) ok = !pending && issue->eCode == XLLM_ERROR_INVALID_ARGUMENT;
            else {
                ok = pending && xllmCallWait(pending, &item, issue) == XLLM_RESULT_OK && issue->eCode == XLLM_ERROR_NONE;
                xllmResponseDestroy(item);
            }
            if (pending) xllmCallDestroy(pending);
        } else if (scenario == 111) {
            xfuture* retained = xrtFutureRef(xllmCallFuture(call));
            ok = retained != NULL;
            if (retained) xrtFutureDestroy(retained);
        } else if (scenario == 112) ok = xrtFutureWaitFor(signal, 0) == XWAIT_OK;
        else if (scenario == 113) ok = xrtFutureState(signal) == XFUTURE_RESOLVED;
        else if (scenario == 77) ok = xrtFutureDone(xllmCallFuture(call));
        else if (scenario == 78) {
            ok = xllmCallWait(call, &item, issue) == XLLM_RESULT_ERROR && issue->eCode == XLLM_ERROR_INVALID_ARGUMENT;
            xllmResponseDestroy(item);
        } else if (scenario == 79) ok = !xllmCallCancel(call);
        else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    if (signal) xrtFutureDestroy(signal);
    if (observe) {
        xllm_response* reply = NULL;
        ok = ok && xllmCallWait(call, &reply, issue) == XLLM_RESULT_OK;
        xllmResponseDestroy(reply);
    }
    if (call) xllmCallDestroy(call);
    if (cancel) {
        xllmRequestSetCancel(request, NULL);
        xrtCancelDestroy(cancel);
    }
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}

int xllmResponseReference(size_t count, int scenario, const char* url, XllmSample* sample)
{
    xllm_client_config config;
    xllmClientConfigInit(&config);
    config.sBaseUrl = url;
    config.sModel = "local";
    config.sReasoningEffort = NULL;
    config.uMaxAttempts = 1;
    config.uTimeoutMs = 4000;
    if (scenario == 80) {
        config.pModelProfile = xllmModelProfileBuiltin("glm-5.2");
        config.sModel = NULL;
        if (!config.pModelProfile) return 0;
    }
    xllm_error issue;
    xllmErrorInit(&issue);
    xllm_client* client = xllmClientCreate(&config, &issue);
    if (!client) return 0;
    xllm_response* response = NULL;
    xllm_request request;
    xllmRequestInit(&request);
    request.bStream = false;
    bool ok = xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "hi");
    if (scenario >= 74) {
        ok = ok && asyncReference(client, &request, &issue, count, scenario, sample);
        xllmRequestUnit(&request);
        xllmClientDestroy(client);
        return ok;
    }
    if (scenario <= 53) xllmRequestSetDeadline(&request, 0);
    if (ok && scenario != 52 && scenario != 59) {
        xllm_result status = xllmClientComplete(client, &request, NULL, &response, &issue);
        ok = scenario == 53 ? status == XLLM_RESULT_TIMEOUT : status == XLLM_RESULT_OK && response;
    }
    XllmSample before;
    xllmSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 52 || scenario == 59) {
            xllm_response* item = NULL;
            xllm_result status = xllmClientComplete(client, &request, NULL, &item, &issue);
            ok = scenario == 52 ? status == XLLM_RESULT_TIMEOUT && issue.eCode == XLLM_ERROR_TIMEOUT :
                                  status == XLLM_RESULT_OK && issue.eCode == XLLM_ERROR_NONE;
            xllmResponseDestroy(item);
        } else if (scenario == 53) ok = !response;
        else if (scenario == 54) ok = response && response->uHttpStatus == 200;
        else if (scenario == 55) ok = response->sContent && xrtUtf8Count(xrtStrView(response->sContent)) == 7;
        else if (scenario == 56) ok = response->iBlockCount && response->pBlocks[0].sText &&
                                     xrtUtf8Count(xrtStrView(response->pBlocks[0].sText)) == 7;
        else if (scenario == 57) ok = response->tStats.tUsage.uTotalTokens == 5;
        else if (scenario == 58) {
            xllm_message message;
            xllmMessageInit(&message, XLLM_ROLE_ASSISTANT);
            ok = xllmMessageFromResponse(response, &message) && message.eRole == XLLM_ROLE_ASSISTANT;
            xllmMessageUnit(&message);
        } else if (scenario == 60) {
            const xllm_response* alias = response;
            ok = alias && alias->uHttpStatus == response->uHttpStatus;
        } else if (scenario == 71) {
            xllm_history* history = xllmHistoryCreate();
            ok = history && xllmHistoryAddFromResponse(history, response) && xllmHistoryCount(history) == 1;
            xllmHistoryDestroy(history);
        } else ok = false;
    }
    double elapsed = xrtTimer() - start;
    xllmSampleHeap(sample);
    xllmResponseDestroy(response);
    xllmRequestUnit(&request);
    xllmClientDestroy(client);
    sample->Elapsed = elapsed;
    sample->Allocations -= before.Allocations;
    sample->Reallocations -= before.Reallocations;
    return ok;
}
