/* Private, single-threaded test build. The installed providers do not contain
 * the test allocator or its controls. Keep the production entry point intact. */
#define XLLM_TEST_ALLOCATOR
#include "../../native/xllm.c"
#include "test_allocator.h"

static size_t remaining, live;
static bool armed, hit;
static bool observing;
static void* observed[4];
static size_t changes;

void xl6XllmTestObserve(void)
{
    for (size_t i = 0; i < 4; ++i) observed[i] = NULL;
    observing = true;
    changes = 0;
}

static size_t slot(void* p)
{
    for (size_t i = 0; i < 4; ++i) if (observed[i] == p) return i;
    return 4;
}

static void note(void* p)
{
    if (!observing || !p) return;
    ++changes;
    size_t i = slot(NULL);
    if (i < 4) observed[i] = p;
}

size_t xl6XllmTestChanges(void) { return changes; }
bool xl6XllmTestSame(const char* text) { return text && slot((void*)text) < 4; }
bool xl6XllmTestReleased(void)
{
    observing = false;
    for (size_t i = 0; i < 4; ++i) if (observed[i]) return false;
    return true;
}

static bool reject(void)
{
    if (!armed) return false;
    if (remaining) {
        --remaining;
        return false;
    }
    armed = false;
    hit = true;
    return true;
}

static void* allocateBlock(size_t size)
{
    if (reject()) return NULL;
    void* p = malloc(size);
    if (p) ++live;
    note(p);
    return p;
}

static void freeBlock(void* p)
{
    if (observing && p) {
        size_t i = slot(p);
        if (i < 4) observed[i] = NULL;
    }
    if (p) --live;
    free(p);
}

static void* resizeBlock(void* p, size_t size)
{
    if (!p) return allocateBlock(size);
    if (!size) {
        freeBlock(p);
        return NULL;
    }
    if (reject()) return NULL;
    size_t i = observing ? slot(p) : 4;
    void* newer = realloc(p, size);
    if (newer && i < 4) observed[i] = NULL;
    note(newer);
    return newer;
}

void xl6XllmTestInstall(void)
{
    const xllm_allocator allocator = {allocateBlock, resizeBlock, freeBlock};
    xllm__set_allocator(&allocator);
}

void xl6XllmTestFailAfter(size_t count)
{
    remaining = count;
    armed = true;
    hit = false;
}

bool xl6XllmTestDisarm(void)
{
    armed = false;
    return hit;
}

size_t xl6XllmTestLive(void) { return live; }
void xl6XllmTestReset(void) { xllm__set_allocator(NULL); }

/* Independently owned inline test data. No private allocator is installed
 * while real model transfers run. The record uses the provider allocator so
 * xllmResponseDestroy can release any partially prepared fixture. */
int xl6XllmTestResponse(XL6XllmCompletion** output)
{
    *output = NULL;
    xllm_response* response = xllm__calloc(1, sizeof(*response));
    if (!response) return -1;
    response->sContent = xllm__strdup("answer");
    response->sReasoningContent = xllm__strdup("plan");
    response->pBlocks = xllm__calloc(2, sizeof(*response->pBlocks));
    if (!response->pBlocks || !response->sContent || !response->sReasoningContent) goto failed;
    response->iBlockCount = 2;
    response->pBlocks[0].eKind = XLLM_BLOCK_REASONING;
    response->pBlocks[0].sText = xllm__strdup("plan");
    response->pBlocks[0].sNative = xllm__strdup("opaque");
    response->pBlocks[1].eKind = XLLM_BLOCK_TEXT;
    response->pBlocks[1].sText = xllm__strdup("answer");
    response->pToolCalls = xllm__calloc(1, sizeof(*response->pToolCalls));
    if (!response->pBlocks[0].sText || !response->pBlocks[0].sNative ||
        !response->pBlocks[1].sText || !response->pToolCalls) goto failed;
    response->iToolCallCount = response->iToolCallCap = 1;
    response->pToolCalls[0].sId = xllm__strdup("a");
    response->pToolCalls[0].sName = xllm__strdup("today");
    response->pToolCalls[0].sArgumentsJson = xllm__strdup("{}");
    if (!response->pToolCalls[0].sId || !response->pToolCalls[0].sName ||
        !response->pToolCalls[0].sArgumentsJson) goto failed;
    XL6XllmCompletion* result = xrtMalloc(sizeof(*result));
    if (!result) goto failed;
    *result = (XL6XllmCompletion){ XLLM_RESULT_OK, response, NULL };
    *output = result;
    return 0;

failed:
    xllmResponseDestroy(response);
    return -1;
}

/* Exercise both interruption kinds without depending on worker timing.
 * An unrelated error must remain visible to the checked call boundary. */
int xl6XllmTestInterrupted(bool timeout, bool unrelated, XL6XllmCompletion** output)
{
    XL6XllmCompletion* item = xrtMalloc(sizeof(*item));
    *output = item;
    if (!item) return -1;
    item->response = NULL;
    item->result = timeout ? XLLM_RESULT_TIMEOUT : XLLM_RESULT_CANCELLED;
    xrtSetErrorInfo(unrelated ? XERR_ARGUMENT : (timeout ? XERR_TIMEOUT : XERR_CANCELLED),
                    "test.transport", 17, "interrupted wait");
    xl6XllmCaptureInterruption(item);
    return 0;
}

bool xl6XllmTestShared(const xllm_request* request, const XL6XllmSharedMessage* message,
                       const XL6XllmSharedTools* tools, size_t messageRefs, size_t toolRefs)
{
    if (!request || !message || !tools || !request->iMessageCount || !request->iToolCount ||
        !request->pbMessageBorrowed || !request->pbMessageBorrowed[0] ||
        !request->pbToolBorrowed || !request->pbToolBorrowed[0] ||
        message->references != messageRefs || tools->references != toolRefs) return false;
    const xllm_message* borrowed = request->pMessages;
    const xllm_tool* first = request->pTools;
    return borrowed != &message->value && first != tools->items &&
           borrowed->iPartCount == 1 && borrowed->pParts == message->value.pParts &&
           borrowed->pParts[0].pData && borrowed->pParts[0].pData == message->value.pParts[0].pData &&
           borrowed->sReasoningContent && borrowed->sReasoningContent == message->value.sReasoningContent &&
           borrowed->pToolCalls && borrowed->pToolCalls == message->value.pToolCalls &&
           first->sName && first->sName == tools->items->sName &&
           first->sDescription && first->sDescription == tools->items->sDescription &&
           first->sParametersJson && first->sParametersJson == tools->items->sParametersJson;
}

/* A partial group hold must unwind before publishing the new default.
 * All calls here are synchronous. Clear the table before leaving the
 * harness, including on the failure path. */
typedef struct HookHolds {
    size_t held;
    size_t limit;
} HookHolds;

static bool holdHook(const void* data)
{
    HookHolds* state = (HookHolds*)data;
    if (state->held >= state->limit) return false;
    ++state->held;
    return true;
}

static bool dropHook(const void* data)
{
    HookHolds* state = (HookHolds*)data;
    if (!state->held) return false;
    --state->held;
    return true;
}

static bool veto(xllm_client* client, xllm_request* request, void* data)
{
    (void)client;
    (void)request;
    (void)data;
    return false;
}

bool xl6XllmTestPublish(XL6XllmClient* client)
{
    HookHolds a = {0, 3}, b = {0, 1};
    XL6XllmCallbackOwner first = {{&a, NULL}, holdHook, dropHook};
    XL6XllmCallbackOwner second = {{&b, NULL}, holdHook, dropHook};
    xllm_hooks one = {.pOnRequest = veto, .pUserData = &a};
    xllm_hooks two = {.pOnRequest = veto, .pUserData = &b};
    if (client->references != 1 || client->hooks || !xl6XllmRetainClient(client)) return false;
    bool ok = xl6XllmClientSetHooks(client, &one, &first) && a.held == 2;
    XL6XllmHooks* old = client->hooks;
    ok = ok && !xl6XllmClientSetHooks(client, &two, &second) && !b.held && a.held == 2 &&
         client->hooks == old && client->native->tHooks.pUserData == &a;
    a.limit = 2;
    if (xl6XllmRetainClient(client)) {
        xl6XllmReleaseClient(client);
        ok = false;
    }
    ok = ok && client->references == 2 && a.held == 2;
    b.limit = 2;
    XL6XllmOperation outer, inner;
    xl6XllmEnter(&outer, client, NULL);
    xl6XllmEnter(&inner, client, NULL);
    ok = ok && xl6XllmClientSetHooks(client, &two, &second) && a.held == 1 && b.held == 2;
    xl6XllmLeave(&inner);
    ok = ok && a.held == 1;
    xl6XllmLeave(&outer);
    ok = ok && !a.held;
    xl6XllmReleaseClient(client);
    ok = ok && b.held == 1;
    return xl6XllmClientSetHooks(client, NULL, NULL) && ok && !b.held && !a.held;
}
