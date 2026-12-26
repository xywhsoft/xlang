#include "xlang_xllm_data.h"
#include <string.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_x509_store_internal.h>
#include <xl_foreign_net.h>

static bool destroyPart(void* raw)
{
    xllmPartUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmPartPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.part", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyPart, .DestroyUnadopted = destroyPart
};

static bool destroyMessage(void* raw)
{
    xllmMessageUnit(raw);
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.message", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyMessage, .DestroyUnadopted = destroyMessage
};

/* The public request is the first member. This keeps the exact provider
 * pointer for every existing getter and setter. Only the view methods need
 * the following lender slots. All operations run on the creator thread. */
typedef struct XL6XllmLenders {
    size_t count;
    size_t capacity;
    XL6XllmSharedMessage* messages[];
} XL6XllmLenders;

typedef struct XL6XllmRequest {
    xllm_request value;
    XL6XllmLenders* lenders;
    XL6XllmSharedTools* tools;
    XL6XllmRequestLoan* loans;
    bool active;
} XL6XllmRequest;

int xl6XllmRequestOpen(xllm_request** output)
{
    XL6XllmRequest* item = xrtMalloc(sizeof(*item));
    *output = NULL;
    if (!item) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    item->active = false;
    item->loans = NULL;
    item->lenders = NULL;
    item->tools = NULL;
    xllmRequestInit(&item->value);
    *output = &item->value;
    return 0;
}

void xl6XllmReleaseSharedMessage(XL6XllmSharedMessage* item)
{
    if (!item || --item->references) return;
    xllmMessageUnit(&item->value);
    xrtFree(item);
}

static bool destroySharedMessage(void* raw)
{
    xl6XllmReleaseSharedMessage(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmSharedMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.shared-message", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySharedMessage, .DestroyUnadopted = destroySharedMessage
};

int xl6XllmMoveMessage(xllm_message* source, XL6XllmSharedMessage** output)
{
    XL6XllmSharedMessage* item = xrtMalloc(sizeof(*item));
    *output = item;
    if (!item) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    item->value = *source;
    item->references = 1;
    xllmMessageInit(source, item->value.eRole);
    return 0;
}

void xl6XllmReleaseSharedTools(XL6XllmSharedTools* item)
{
    if (!item || --item->references) return;
    /* Use the provider's original tool destructors and allocator. */
    xllm_request owner;
    xllmRequestInit(&owner);
    owner.pTools = item->items;
    owner.iToolCount = owner.iToolCap = item->count;
    xllmRequestUnit(&owner);
    xrtFree(item);
}

static bool destroySharedTools(void* raw)
{
    xl6XllmReleaseSharedTools(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmSharedToolsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.shared-tools", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySharedTools, .DestroyUnadopted = destroySharedTools
};

int xl6XllmMoveTools(xllm_request* source, XL6XllmSharedTools** output)
{
    *output = NULL;
    if (source->pbToolBorrowed) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    XL6XllmSharedTools* item = xrtMalloc(sizeof(*item));
    if (!item) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    *item = (XL6XllmSharedTools){source->pTools, source->iToolCount, 1};
    source->pTools = NULL;
    source->iToolCount = source->iToolCap = 0;
    *output = item;
    return 0;
}

bool xl6XllmRequestSetToolsView(xllm_request* request, XL6XllmSharedTools* source)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    if (source && source->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (!xllmRequestSetToolsView(request, source ? source->items : NULL, source ? source->count : 0))
        return false;
    XL6XllmSharedTools* previous = owner->tools;
    if (source && source->count) {
        ++source->references;
        owner->tools = source;
    } else owner->tools = NULL;
    xl6XllmReleaseSharedTools(previous);
    return true;
}

bool xl6XllmRequestAddMessageView(xllm_request* request, XL6XllmSharedMessage* source)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    XL6XllmLenders* keep = owner->lenders;
    if (source->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (!keep || keep->count == keep->capacity) {
        size_t limit = (SIZE_MAX - sizeof(*keep)) / sizeof(*keep->messages);
        if (keep && keep->capacity > limit / 2) {
            xrtSetErrorKind(XERR_RANGE);
            return false;
        }
        size_t capacity = keep ? keep->capacity * 2 : 8;
        size_t bytes = sizeof(*keep) + capacity * sizeof(*keep->messages);
        bool first = !keep;
        XL6XllmLenders* next = keep ? xrtRealloc(keep, bytes) : xrtMalloc(bytes);
        if (!next) {
            xrtSetErrorKind(XERR_MEMORY);
            return false;
        }
        if (first) next->count = 0;
        next->capacity = capacity;
        owner->lenders = keep = next;
    }
    if (!xllmRequestAddMessageView(request, &source->value)) return false;
    ++source->references;
    keep->messages[keep->count++] = source;
    return true;
}

bool xl6XllmRequestHasLoans(const xllm_request* request)
{
    return ((const XL6XllmRequest*)request)->loans != NULL;
}

void xl6XllmRequestRefreshLoan(xllm_request* request, const uint64_t* generation)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    for (XL6XllmRequestLoan* item = owner->loans; item; item = item->next)
        if (item->generation == generation) item->expectedGeneration = *generation;
}

bool xl6XllmRequestAttachLoan(xllm_request* request, XL6_ForeignView* writer, const uint64_t* generation,
                              const uint64_t* turn, const size_t* entries, XL6XllmRequestLoan** added)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    *added = NULL;
    for (XL6XllmRequestLoan* item = owner->loans; item; item = item->next)
        if (item->writer == writer) return true;
    XL6XllmRequestLoan* item = xrtMalloc(sizeof(*item));
    if (!item) {
        xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        xrtFree(item);
        return false;
    }
    *item = (XL6XllmRequestLoan){xl6ForeignViewNativePinV1(writer), generation, turn, entries,
                                 *generation, *turn, *entries, owner->loans};
    if (!item->writer) {
        xrtFree(item);
        (void)xrtOwnershipScopeEnd(&mutation);
        return false;
    }
    *added = owner->loans = item;
    return xrtOwnershipScopeEnd(&mutation);
}

static void detachLoan(XL6XllmRequest* owner)
{
    XL6XllmRequestLoan* current = owner->loans;
    owner->loans = current->next;
    xl6ForeignViewNativeUnpinV1(current->writer);
    xrtFree(current);
}

bool xl6XllmRequestDropLoan(xllm_request* request, XL6XllmRequestLoan* added)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    if (!added || owner->loans != added) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) return false;
    detachLoan(owner);
    return xrtOwnershipScopeEnd(&mutation);
}

/* Replacement and destruction already hold a mutation scope when needed. */
void xl6XllmRequestDropLoans(xllm_request* request)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    while (owner->loans) detachLoan(owner);
}

/* A render callback can capture the original Request. Refuse re-entry
 * while a call is using its lender slots. The callback's RenderRequest
 * is scoped and only offers append operations and scalar counts.
 * Inspect each borrow stamp inside a live creator-thread writer call. */
static bool beginRequest(void* raw, void* storage)
{
    XL6XllmRequest* owner = raw;
    if (owner->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    for (const XL6XllmRequestLoan* item = owner->loans; item; item = item->next) {
        XL6_ForeignViewCallV1 call = {0};
        uint8_t writerScope = 0;
        if (!xl6ForeignViewCallBeginV1(item->writer, &call, &writerScope, sizeof(writerScope))) return false;
        bool valid = *item->generation == item->expectedGeneration && *item->turn == item->expectedTurn &&
                     *item->entries == item->expectedEntries;
        if (!xl6ForeignViewCallEndV1(&call)) return false;
        if (!valid) {
            xrtSetErrorKind(XERR_STATE);
            return false;
        }
    }
    owner->active = true;
    ((XL6XllmRequestScope*)storage)->active = &owner->active;
    return true;
}

/* An in-flight foreign call is already pinned. A request has no other
 * activity. Destruction may discard stale borrows without reading them. */
static bool requestBusy(const void* raw)
{
    (void)raw;
    return false;
}

static bool endRequest(void* storage)
{
    *((XL6XllmRequestScope*)storage)->active = false;
    return true;
}

/* The request borrows the first member. Upstream copies that table,
 * including its userdata, once per operation. With no wire hooks the
 * original typed callbacks and userdata go straight to the provider. */
struct XL6XllmHooks {
    xllm_hooks table;
    XL6XllmCallbackOwner owner;
    size_t users;
    XL6XllmHooks* next;
};

typedef struct XL6XllmWireHooks {
    XL6XllmHooks base;
    xllm_hooks original;
} XL6XllmWireHooks;

/* A wire hook can replace the body more than once. The provider frees
 * its input and consumes the last replacement even on rejection. */
static bool invokeWire(xllm_client* client, xllm_wire* wire, void* data,
                       bool (*hook)(xllm_client*, xllm_wire*, void*))
{
    XL6XllmWire temp = {*wire, wire->sBody};
    bool ok = hook(client, &temp.value, data);
    /* A received empty body may be a non-owning literal when the raw
     * buffer is NULL. Never give that literal back as a replacement. */
    if (!wire->iBodyCapacity && wire->sBody && !wire->iBodySize && temp.value.sBody == wire->sBody) {
        if (ok) ok = xl6XllmWireCopy(&temp.value, (xstrview){0});
        if (!ok) temp.value.sBody = NULL;
    }
    *wire = temp.value;
    return ok;
}

static bool requestWire(xllm_client* client, xllm_wire* wire, void* raw)
{
    const xllm_hooks* hooks = raw;
    return invokeWire(client, wire, hooks->pUserData, hooks->pOnRequestBody);
}

static bool responseWire(xllm_client* client, xllm_wire* wire, void* raw)
{
    const xllm_hooks* hooks = raw;
    return invokeWire(client, wire, hooks->pUserData, hooks->pOnResponseBody);
}

/* A single userdata field is shared with both wire callbacks. */
static bool hookRequest(xllm_client* client, xllm_request* request, void* raw)
{
    const xllm_hooks* hooks = raw;
    return hooks->pOnRequest(client, request, hooks->pUserData);
}

static bool hookRetry(xllm_client* client, const xllm_diagnostics* diagnostics, uint32_t attempt, void* raw)
{
    const xllm_hooks* hooks = raw;
    return hooks->pOnRetry(client, diagnostics, attempt, hooks->pUserData);
}

static bool hookTool(xllm_client* client, xllm_tool_call* tool, uint32_t index, void* raw)
{
    const xllm_hooks* hooks = raw;
    return hooks->pOnToolCall(client, tool, index, hooks->pUserData);
}

static bool hookResponse(xllm_client* client, xllm_response* response, void* raw)
{
    const xllm_hooks* hooks = raw;
    return hooks->pOnResponse(client, response, hooks->pUserData);
}

static bool retainHooks(XL6XllmHooks* slot)
{
    if (!slot) return true;
    if (slot->users == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (!slot->owner.Hold(slot->owner.reference.Data)) return false;
    ++slot->users;
    return true;
}

static void dropHooks(XL6XllmHooks* slot, size_t count)
{
    if (!slot || !count) return;
    XL6XllmCallbackOwner owner = slot->owner;
    slot->users -= count;
    if (!slot->users) xrtFree(slot);
    xerror* previous = xrtTakeError();
    while (count--) (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

void xl6XllmReleaseHooks(const xllm_hooks* table)
{
    dropHooks((XL6XllmHooks*)table, 1);
}

static XL6XllmHooks* newHooks(const xllm_hooks* hooks, const XL6XllmCallbackOwner* owner, size_t count)
{
    if (!hooks || !hooks->pUserData || !owner->reference.Data || !owner->Hold || !owner->Drop || !count) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    if (count == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    bool wire = hooks->pOnRequestBody || hooks->pOnResponseBody;
    XL6XllmHooks* slot = xrtMalloc(wire ? sizeof(XL6XllmWireHooks) : sizeof(*slot));
    if (!slot) {
        xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    *slot = (XL6XllmHooks){.owner = *owner};
    if (!wire) slot->table = *hooks;
    else {
        xllm_hooks* original = &((XL6XllmWireHooks*)slot)->original;
        *original = *hooks;
        slot->table = (xllm_hooks){
            .pOnRequest = hooks->pOnRequest ? hookRequest : NULL,
            .pOnRequestBody = hooks->pOnRequestBody ? requestWire : NULL,
            .pOnRetry = hooks->pOnRetry ? hookRetry : NULL,
            .pOnResponseBody = hooks->pOnResponseBody ? responseWire : NULL,
            .pOnToolCall = hooks->pOnToolCall ? hookTool : NULL,
            .pOnResponse = hooks->pOnResponse ? hookResponse : NULL,
            .pUserData = original
        };
    }
    while (slot->users < count) {
        if (!retainHooks(slot)) {
            if (slot->users) dropHooks(slot, slot->users);
            else xrtFree(slot);
            return NULL;
        }
    }
    return slot;
}

bool xl6XllmRequestSetHooks(xllm_request* request, const xllm_hooks* hooks, const XL6XllmCallbackOwner* owner)
{
    const xllm_hooks* old = request->pHooks;
    if (!owner && !old) return true;
    XL6XllmHooks* next = owner ? newHooks(hooks, owner, 1) : NULL;
    if (owner && !next) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        dropHooks(next, 1);
        return false;
    }
    request->pHooks = next ? &next->table : NULL;
    bool ended = xrtOwnershipScopeEnd(&mutation);
    xl6XllmReleaseHooks(old);
    return ended;
}

bool xl6XllmClientSetHooks(XL6XllmClient* client, const xllm_hooks* hooks, const XL6XllmCallbackOwner* owner)
{
    if (client->workerReaders) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    size_t count = client->references;
    XL6XllmHooks* old = client->hooks;
    XL6XllmHooks* next = owner ? newHooks(hooks, owner, count) : NULL;
    if (owner && !next) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        dropHooks(next, count);
        return false;
    }
    bool ok = xl6XllmInstallHooks(client->native, next ? &next->table : NULL);
    if (ok) {
        client->hooks = next;
        /* A session may issue several operations under one native call.
         * Transfer one old hold to its outer stack frame only on mutation.
         * Async calls have their own independent snapshot. */
        if (old && client->active) {
            XL6XllmOperation* outer = client->active;
            while (outer->previous) outer = outer->previous;
            old->next = outer->displaced;
            outer->displaced = old;
            --count;
        }
    }
    bool ended = xrtOwnershipScopeEnd(&mutation);
    dropHooks(ok ? old : next, count);
    return ok && ended;
}

void xl6XllmDrainHooks(XL6XllmHooks* slot)
{
    while (slot) {
        XL6XllmHooks* next = slot->next;
        slot->next = NULL;
        dropHooks(slot, 1);
        slot = next;
    }
}

static bool pinClientEngine(xnetengine* engine, const struct xtlsclientconfig* tls, void* data)
{
    (void)tls;
    if (xrtNetEngineCurrent(engine)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    if (!xrtNetEnginePin(engine)) return false;
    *(xnetengine**)data = engine;
    return true;
}

static void unpinClientEngine(xnetengine* engine)
{
    if (!engine) return;
    xerror* primary = xrtTakeError();
    (void)xrtNetEngineUnpin(engine);
    if (primary) xrtSetErrorTake(primary);
}

int xl6XllmClientOpenTrusted(const xllm_client_config* settings, xllm_error* issue, xvalue* trust,
    const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output)
{
    *output = NULL;
    xvalue* handle = xrtValueObjectGet(trust, XRT_STR_LITERAL("handle"));
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(handle, xl6X509StoreSnapshotHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;

    /* XLLM borrows this store. Its TLS verifier copies the anchors during
     * creation. Keep the snapshot alive until the native client's final drop. */
    xllm_client_config local = *settings;
    local.pX509Store = ((const XL6_X509StoreVersionV1*)access.raw)->value;
    xvalue* owner = xrtValueRetain(trust);
    int result = owner ? xl6XllmClientOpen(&local, issue, text, profile, output) : -1;
    xerror* primary = xrtTakeError();
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (*output) xl6XllmReleaseClient(*output);
        *output = NULL;
        result = -1;
    }
    if (*output) (*output)->trust = owner;
    else if (owner) xrtValueRelease(owner);
    if (primary) xrtSetErrorTake(primary);
    return result;
}

static int openOnEngine(const xllm_client_config* settings, xvalue* engine, xllm_error* issue,
    const XL6XllmClientText* text, const xllm_model_profile* profile, xvalue* trust, XL6XllmClient** output)
{
    *output = NULL;
    xnetengine* borrowed = NULL;
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!handle || !xl6ForeignNetClientVisitV1(handle, NULL, pinClientEngine, &borrowed)) {
        unpinClientEngine(borrowed);
        return -1;
    }

    /* Do not store the borrowed pointer in the reusable settings. */
    xllm_client_config local = *settings;
    local.pNetEngine = borrowed;
    int result = trust ? xl6XllmClientOpenTrusted(&local, issue, trust, text, profile, output)
                       : xl6XllmClientOpen(&local, issue, text, profile, output);
    if (*output) (*output)->borrowed = borrowed;
    else unpinClientEngine(borrowed);
    return result;
}

int xl6XllmClientOpenOn(const xllm_client_config* settings, xvalue* engine, xllm_error* issue,
    const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output)
{
    return openOnEngine(settings, engine, issue, text, profile, NULL, output);
}

int xl6XllmClientOpenTrustedOn(const xllm_client_config* settings, xvalue* engine, xllm_error* issue,
    xvalue* trust, const XL6XllmClientText* text, const xllm_model_profile* profile, XL6XllmClient** output)
{
    return openOnEngine(settings, engine, issue, text, profile, trust, output);
}

/* A native consumer can start its own thread for a nested model call.
 * Never enter a language exchange, or touch its state, from that thread. */
static bool exchangeOnCreator(void* data, const xllm_exchange_request* request,
                              xllm_exchange_response* response, xllm_error* error)
{
    const XL6XllmClient* client = data;
    if (xrtThreadCurrentId() != client->exchangeThread) {
        if (error) {
            xllmErrorInit(error);
            error->eCode = XLLM_ERROR_HOOK;
            memcpy(error->sMessage, "exchange requires creator thread", sizeof("exchange requires creator thread"));
        }
        return false;
    }
    return client->exchangeHandler(client->exchangeData, request, response, error);
}

int xl6XllmClientOpenExchange(const xllm_client_config* settings, xllm_error* issue,
    const char* baseUrl, const char* model, xllm_exchange_fn handler, void* data,
    const XL6XllmCallbackOwner* owner, XL6XllmClient** output)
{
    *output = NULL;
    if (!handler || !data || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    XL6XllmClient* client = xrtCalloc(1, sizeof(*client));
    if (!client) { xrtSetErrorKind(XERR_MEMORY); return -1; }
    client->exchangeThread = xrtThreadCurrentId();
    client->exchangeHandler = handler;
    client->exchangeData = data;
    client->references = 1;
    XL6XllmClientText text = {.sBaseUrl = baseUrl, .sModel = model};
    xllm_client_config config = xl6XllmClientSettings(settings, &text, NULL);
    config.OnExchange = exchangeOnCreator;
    config.pExchangeData = client;
    client->native = xllmClientCreate(&config, issue);
    if (!client->native) { xrtFree(client); return 0; }
    *output = client;
    if (!owner->Hold(owner->reference.Data)) {
        xl6XllmReleaseClient(*output);
        *output = NULL;
        return -1;
    }
    (*output)->exchange = *owner;
    return 0;
}

bool xl6XllmRetainClient(XL6XllmClient* client)
{
    if (client->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    if (client->borrowed && !xrtNetEnginePin(client->borrowed)) return false;
    if (client->trust && !xrtValueRetain(client->trust)) {
        unpinClientEngine(client->borrowed);
        return false;
    }
    if (!retainHooks(client->hooks)) {
        if (client->trust) xrtValueRelease(client->trust);
        unpinClientEngine(client->borrowed);
        return false;
    }
    if (client->exchange.Hold && !client->exchange.Hold(client->exchange.reference.Data)) {
        dropHooks(client->hooks, 1);
        if (client->trust) xrtValueRelease(client->trust);
        unpinClientEngine(client->borrowed);
        return false;
    }
    ++client->references;
    return true;
}

bool xl6XllmTraceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6XllmClient* client = raw;
    if (!client) return true;
    if (client->borrowed && !visit(xrtNetEngineOwnership(client->borrowed), context)) return false;
    if (client->trust && !visit(xrtValueOwnership(client->trust), context)) return false;
    if (client->exchange.Hold && !visit(client->exchange.reference, context)) return false;
    return !client->hooks || visit(client->hooks->owner.reference, context);
}

static bool traceCall(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6XllmCall* call = raw;
    if (call->streaming && !visit(((const XL6XllmStreamCall*)call)->events.reference, context))
        return false;
    return xl6XllmTraceClient(call->client, visit, context) &&
           (!call->snapshot || visit(call->snapshot->owner.reference, context));
}

static bool traceRequest(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const xllm_request* request = raw;
    const XL6XllmRequest* owner = raw;
    for (const XL6XllmRequestLoan* item = owner->loans; item; item = item->next)
        if (!visit(xl6ForeignViewOwnershipV1(item->writer), context)) return false;
    if (request->pHooks && !visit(((const XL6XllmHooks*)request->pHooks)->owner.reference, context)) return false;
    return !request->pCancel || visit(xrtCancelOwnership(request->pCancel), context);
}

/* Upstream stores only a borrow. Keep an independent XRT reference in the
 * request until replacement or finalization. Never retain the handle access. */
static xcancel* retainCancelToken(xvalue* token)
{
    XL6_NativeHandleAccessV1 access = {0};
    xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return NULL;
    xcancel* cancel = xrtCancelRef(access.raw);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (cancel) xrtCancelDestroy(cancel);
        return NULL;
    }
    return cancel;
}

/* This token interrupts one wait. Cancelling the transport requires
 * xllmCallCancel, since the promise owns a child of the call's token. */
int xl6XllmFutureWaitCancel(xfuture* future, int64 timeout, xvalue* token, int* status)
{
    xcancel* cancel = retainCancelToken(token);
    if (!cancel) return 0;
    *status = (int)xrtFutureWaitForCancel(future, timeout, cancel);
    xrtCancelDestroy(cancel);
    return 1;
}

bool xl6XllmRequestSetCancel(xllm_request* request, xvalue* token)
{
    xcancel* next = token ? retainCancelToken(token) : NULL;
    if (token && !next) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        if (next) xrtCancelDestroy(next);
        return false;
    }
    xcancel* previous = request->pCancel;
    xllmRequestSetCancel(request, next);
    if (previous) xrtCancelDestroy(previous);
    return xrtOwnershipScopeEnd(&mutation);
}

/* After replacement, the provider has already discarded both borrowed arrays. */
void xl6XllmRequestDropLenders(xllm_request* request)
{
    XL6XllmRequest* owner = (XL6XllmRequest*)request;
    if (owner->lenders) {
        for (size_t i = 0; i < owner->lenders->count; ++i)
            xl6XllmReleaseSharedMessage(owner->lenders->messages[i]);
        xrtFree(owner->lenders);
        owner->lenders = NULL;
    }
    xl6XllmReleaseSharedTools(owner->tools);
    owner->tools = NULL;
}

static bool destroyRequest(void* raw)
{
    xllm_request* request = raw;
    if (request->pCancel && !xl6XllmRequestSetCancel(request, NULL)) return false;
    XL6XllmRequest* owner = raw;
    if (request->pHooks && !xl6XllmRequestSetHooks(request, NULL, NULL)) return false;
    if (owner->loans) {
        xrtownershipscope mutation = {0};
        if (!xrtOwnershipMutationBegin(&mutation)) return false;
        xl6XllmRequestDropLoans(request);
        if (!xrtOwnershipScopeEnd(&mutation)) return false;
    }
    xllmRequestUnit(request);
    xl6XllmRequestDropLenders(request);
    xrtFree(owner);
    return true;
}

void xl6XllmRequestRollback(xllm_request* request)
{
    /* The factory has not published this request or attached any token. */
    if (request) (void)destroyRequest(request);
}

const XL6_ForeignViewDescriptorV1 xl6XllmRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.request", .watchAlignment = 1,
    .callBytes = sizeof(XL6XllmRequestScope), .callAlignment = _Alignof(XL6XllmRequestScope),
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE,
    .Busy = requestBusy, .CallBegin = beginRequest, .CallEnd = endRequest,
    .TraceRaw = traceRequest, .Destroy = destroyRequest, .DestroyUnadopted = destroyRequest
};

static bool destroyError(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmErrorPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.error", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyError, .DestroyUnadopted = destroyError
};

/* Only mutable profiles reach this policy. Their sId owns one contiguous
 * allocation, with sModel pointing inside it. Built-ins own neither. */
static bool destroyProfile(void* raw)
{
    xllm_model_profile* profile = raw;
    if (profile->sId) xrtFree((void*)profile->sId);
    xrtFree(profile);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmProfilePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.profile", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyProfile, .DestroyUnadopted = destroyProfile
};

void xl6XllmProfileReset(xllm_model_profile* profile)
{
    if (profile->sId) xrtFree((void*)profile->sId);
    xllmModelProfileInit(profile);
}

static bool replaceIdentity(xllm_model_profile* profile, xstrview id, xstrview model)
{
    if (id.Size > SIZE_MAX - 2 || model.Size > SIZE_MAX - 2 - id.Size) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    char* pair = xrtMalloc(id.Size + model.Size + 2);
    if (!pair) {
        xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    if (id.Size) memcpy(pair, id.Data, id.Size);
    pair[id.Size] = 0;
    char* next = pair + id.Size + 1;
    if (model.Size) memcpy(next, model.Data, model.Size);
    next[model.Size] = 0;
    const char* old = profile->sId;
    profile->sId = pair;
    profile->sModel = next;
    if (old) xrtFree((void*)old);
    return true;
}

bool xl6XllmProfileCopyIdentity(xllm_model_profile* profile, xstrview id, xstrview model)
{
    if ((id.Size && (!id.Data || memchr(id.Data, 0, id.Size))) ||
        (model.Size && (!model.Data || memchr(model.Data, 0, model.Size)))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    return replaceIdentity(profile, id, model);
}

/* GetModelProfile seals the client when it succeeds. Its borrowed strings
 * remain tied to the client. Publish an independent record only after both
 * strings have been copied. Failure leaves the caller's record unchanged. */
int xl6XllmClientCopyProfile(const XL6XllmClient* client, xllm_model_profile* output, bool* found)
{
    xllm_model_profile current;
    *found = xllmClientGetModelProfile(client->native, &current);
    if (!*found) return 1;
    if (!replaceIdentity(output, xrtStrView(current.sId), xrtStrView(current.sModel))) return 0;
    current.sId = output->sId;
    current.sModel = output->sModel;
    *output = current;
    return 1;
}

static void dropEvents(const XL6XllmCallbackOwner* owner)
{
    xerror* previous = xrtTakeError();
    (void)owner->Drop(owner->reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

void xl6XllmReleaseClient(XL6XllmClient* client)
{
    if (!client) return;
    XL6XllmHooks* slot = client->hooks;
    XL6XllmCallbackOwner exchange = client->exchange;
    xnetengine* borrowed = client->borrowed;
    xvalue* trust = client->trust;
    if (!--client->references) {
        xllmClientDestroy(client->native);
        xrtFree(client);
    }
    if (trust) xrtValueRelease(trust);
    unpinClientEngine(borrowed);
    dropHooks(slot, 1);
    if (exchange.Drop) dropEvents(&exchange);
}

static bool destroyClient(void* raw)
{
    xl6XllmReleaseClient(raw);
    return true;
}

void xl6XllmReleaseCall(XL6XllmCall* call)
{
    if (!call) return;
    /* Destroy waits for transport, timers and active callbacks. */
    xllmCallDestroy(call->native);
    if (call->streaming) dropEvents(&((XL6XllmStreamCall*)call)->events);
    dropHooks(call->snapshot, 1);
    xl6XllmReleaseClient(call->client);
    xrtFree(call);
}

static bool destroyCall(void* raw)
{
    xl6XllmReleaseCall(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmCallPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.call", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceCall, .Destroy = destroyCall, .DestroyUnadopted = destroyCall
};

static bool destroyCallFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.call.future", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyCallFuture, .DestroyUnadopted = destroyCallFuture
};

static int startCall(XL6XllmClient* client, const xllm_request* request, const xllm_stream_callbacks* callbacks,
                     XL6XllmCall** output, xllm_error* error, const XL6XllmCallbackOwner* events)
{
    *output = NULL;
    if (!xl6XllmCanBlock(client)) return -1;
    if (client->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XllmCall* call = xrtMalloc(events ? sizeof(XL6XllmStreamCall) : sizeof(*call));
    if (!call) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    XL6XllmHooks* snapshot = request->pHooks ? (XL6XllmHooks*)request->pHooks : client->hooks;
    if (!retainHooks(snapshot)) {
        xrtFree(call);
        return -1;
    }
    if (!xl6XllmRetainClient(client)) {
        dropHooks(snapshot, 1);
        xrtFree(call);
        return -1;
    }
    if (events && !events->Hold(events->reference.Data)) {
        xl6XllmReleaseClient(client);
        dropHooks(snapshot, 1);
        xrtFree(call);
        return -1;
    }
    xllm_call* native = xllmClientStart(client->native, request, callbacks, error);
    if (!native) {
        if (events) dropEvents(events);
        xl6XllmReleaseClient(client);
        dropHooks(snapshot, 1);
        xrtFree(call);
        return 0;
    }
    *call = (XL6XllmCall){native, client, false, events != NULL, snapshot};
    if (events) ((XL6XllmStreamCall*)call)->events = *events;
    *output = call;
    return 0;
}

int xl6XllmStart(XL6XllmClient* client, const xllm_request* request, const xllm_stream_callbacks* callbacks,
                 XL6XllmCall** output, xllm_error* error)
{
    return startCall(client, request, callbacks, output, error, NULL);
}

int xl6XllmStartEvents(XL6XllmClient* client, const xllm_request* request, xllm_error* issue,
    xllm_event_fn event, void* data, const XL6XllmCallbackOwner* owner, XL6XllmCall** output)
{
    if (!event || !data || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop) {
        *output = NULL;
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    const xllm_stream_callbacks callbacks = {data, event};
    return startCall(client, request, &callbacks, output, issue, owner);
}

const XL6_ForeignViewDescriptorV1 xl6XllmClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.client", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = xl6XllmTraceClient, .Destroy = destroyClient, .DestroyUnadopted = destroyClient
};

static bool destroyClientConfig(void* raw)
{
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmClientConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyClientConfig, .DestroyUnadopted = destroyClientConfig
};

static bool traceCompletion(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6XllmCompletion* item = raw;
    return !item->transportError || visit(xrtErrorOwnership(item->transportError), context);
}

static bool destroyCompletion(void* raw)
{
    xl6XllmReleaseCompletion(raw);
    return true;
}

static bool beginCompletion(void* raw, void* storage)
{
    ((XL6XllmCompletionCall*)storage)->result = raw;
    return true;
}

static bool endCompletion(void* storage)
{
    ((XL6XllmCompletionCall*)storage)->result = NULL;
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmCompletionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.completion", .watchAlignment = 1,
    .callBytes = sizeof(XL6XllmCompletionCall), .callAlignment = _Alignof(XL6XllmCompletionCall),
    .CallBegin = beginCompletion, .CallEnd = endCompletion,
    .TraceRaw = traceCompletion, .Destroy = destroyCompletion, .DestroyUnadopted = destroyCompletion
};

/* The response is immutable and remains at one address for the lifetime
 * of its completion. The owner invalidates its child on close. */
static bool watchResponse(void* raw, void* storage, void (*invalidate)(void*), void* user)
{
    (void)invalidate;
    (void)user;
    ((XL6XllmResponseWatch*)storage)->response = raw;
    return true;
}

static void unwatchResponse(void* storage)
{
    ((XL6XllmResponseWatch*)storage)->response = NULL;
}

const XL6_ForeignViewDescriptorV1 xl6XllmResponsePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.response", .watchBytes = sizeof(XL6XllmResponseWatch),
    .watchAlignment = _Alignof(XL6XllmResponseWatch), .callAlignment = 1,
    .Watch = watchResponse, .Unwatch = unwatchResponse
};

static bool destroyHistory(void* raw)
{
    xllmHistoryDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XllmHistoryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm.history", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyHistory, .DestroyUnadopted = destroyHistory
};
