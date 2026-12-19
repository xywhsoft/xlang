#include "xlang_xllm_session_data.h"
#include <__xl_runtime/xl6_native_handle.h>

static XL6SessionTestSlot* newTest(xllm_test_call_proc call, void* data, const XL6SessionCallbackOwner* owner,
                                   XL6XllmClient* client)
{
    if (!call || !data || !owner || !owner->reference.Data || !owner->Hold || !owner->Drop) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    XL6SessionTestSlot* test = xrtMalloc(sizeof(*test));
    if (!test) {
        xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(test);
        return NULL;
    }
    *test = (XL6SessionTestSlot){call, data, *owner, client, 1};
    return test;
}

void xl6SessionDropTest(XL6SessionTestSlot* test)
{
    XL6SessionCallbackOwner owner = test->owner;
    if (!--test->writers) xrtFree(test);
    xerror* previous = xrtTakeError();
    (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

int xl6SessionOpenTest(xllm_test_call_proc call, void* data, const XL6SessionCallbackOwner* owner,
                       xllm_error* issue, const xllm_session_config* config, xllm_session** output)
{
    *output = NULL;
    XL6SessionTestSlot* test = call ? newTest(call, data, owner, NULL) : NULL;
    if (call && !test) return -1;
    *output = xl6SessionNativeOpenTest(config, test, issue);
    if (!*output && test) xl6SessionDropTest(test);
    return 0;
}

bool xl6SessionSetTest(xllm_session* writer, xllm_test_call_proc call, void* data,
                       const XL6SessionCallbackOwner* owner)
{
    XL6SessionDriver old = xl6SessionGetDriver(writer);
    if (!call && !old.test) return xl6SessionNativeSetTest(writer, NULL, old.client);
    XL6SessionTestSlot* next = call ? newTest(call, data, owner, old.client) : NULL;
    if (call && !next) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        if (next) xl6SessionDropTest(next);
        return false;
    }
    bool ok = xl6SessionNativeSetTest(writer, next, old.client);
    bool ended = xrtOwnershipScopeEnd(&mutation);
    XL6SessionTestSlot* displaced = ok ? old.test : next;
    if (displaced) xl6SessionDropTest(displaced);
    return ended && ok;
}

bool xl6SessionBindClient(xllm_session* writer, XL6XllmClient* client)
{
    XL6SessionDriver old = xl6SessionGetDriver(writer);
    if (xl6XllmInFlight(old.client, writer)) return false;
    if (old.client == client) return xllmSessionBindClient(writer, client->native);
    if (client->references == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    /* A private copy is only needed when changing the fallback client
     * on a shared test slot. Transfer the same traced callback reference. */
    XL6SessionTestSlot* next = old.test;
    if (old.test && old.test->writers > 1) {
        next = xrtMalloc(sizeof(*next));
        if (!next) {
            xrtSetErrorKind(XERR_MEMORY);
            return false;
        }
        *next = *old.test;
        next->writers = 1;
    }
    if (!xl6XllmRetainClient(client)) {
        if (next != old.test) xrtFree(next);
        return false;
    }
    bool traced = client->hooks || (old.client && old.client->hooks);
    xrtownershipscope mutation = {0};
    if (traced && !xrtOwnershipMutationBegin(&mutation)) {
        if (next != old.test) xrtFree(next);
        xl6XllmReleaseClient(client);
        return false;
    }
    if (!xllmSessionBindClient(writer, client->native)) {
        if (traced) (void)xrtOwnershipScopeEnd(&mutation);
        if (next != old.test) xrtFree(next);
        xl6XllmReleaseClient(client);
        return false;
    }
    if (next) {
        if (next != old.test) {
            --old.test->writers;
            xl6SessionSetDriverData(writer, next);
        }
        next->client = client;
    } else xl6SessionSetDriverData(writer, client);
    bool ended = !traced || xrtOwnershipScopeEnd(&mutation);
    if (old.client) xl6XllmReleaseClient(old.client);
    return ended;
}

bool xl6SessionForwardDriver(xllm_session* writer, const xllm_session* source)
{
    XL6SessionDriver next = xl6SessionGetDriver(source);
    XL6SessionDriver old = xl6SessionGetDriver(writer);
    if (xl6XllmInFlight(old.client, writer)) return false;
    bool changeTest = next.test != old.test;
    bool changeClient = next.client != old.client;
    if ((changeClient && next.client && next.client->references == SIZE_MAX) ||
        (changeTest && next.test && next.test->writers == SIZE_MAX)) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    xrtownershipscope mutation = {0};
    if (changeTest && next.test) {
        if (!next.test->owner.Hold(next.test->owner.reference.Data)) return false;
        ++next.test->writers;
    }
    if (changeClient && next.client && !xl6XllmRetainClient(next.client)) {
        if (changeTest && next.test) xl6SessionDropTest(next.test);
        return false;
    }
    bool traced = changeTest || (changeClient &&
        ((next.client && next.client->hooks) || (old.client && old.client->hooks)));
    if (traced && !xrtOwnershipMutationBegin(&mutation)) {
        if (changeTest && next.test) xl6SessionDropTest(next.test);
        if (changeClient && next.client) xl6XllmReleaseClient(next.client);
        return false;
    }
    bool ok = xllmSessionForwardDriver(writer, source);
    if (ok && !next.test) xl6SessionSetDriverData(writer, next.client);
    bool ended = !traced || xrtOwnershipScopeEnd(&mutation);
    if (changeTest) {
        XL6SessionTestSlot* displaced = ok ? old.test : next.test;
        if (displaced) xl6SessionDropTest(displaced);
    }
    if (changeClient) xl6XllmReleaseClient(ok ? old.client : next.client);
    return ended && ok;
}

void xl6SessionDropHooks(XL6SessionCallbacks* slot)
{
    XL6SessionCallbackOwner owner = slot->owner;
    if (!--slot->writers) xrtFree(slot);
    xerror* previous = xrtTakeError();
    (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

/* The compiler owns the incoming descriptor and owner on its stack.
 * Publish a separate immutable copy and trace one held edge per writer. */
bool xl6SessionSetHooks(xllm_session* writer, const xllm_session_hooks* hooks, const XL6SessionCallbackOwner* owner)
{
    XL6SessionCallbacks* old = xl6SessionCallbacksOf(writer);
    XL6SessionCallbacks* next = NULL;
    if (owner) {
        if (!hooks || !hooks->pUserData || !owner->reference.Data || !owner->Hold || !owner->Drop) {
            xrtSetErrorKind(XERR_ARGUMENT);
            return false;
        }
        next = xrtMalloc(sizeof(*next));
        if (!next) {
            xrtSetErrorKind(XERR_MEMORY);
            return false;
        }
        if (!owner->Hold(owner->reference.Data)) {
            xrtFree(next);
            return false;
        }
        *next = (XL6SessionCallbacks){*hooks, *owner, 1};
    }
    if (!old && !next) return xllmSessionSetHooks(writer, NULL);
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        if (next) xl6SessionDropHooks(next);
        return false;
    }
    bool ok = xllmSessionSetHooks(writer, next ? &next->hooks : NULL);
    bool ended = xrtOwnershipScopeEnd(&mutation);
    XL6SessionCallbacks* displaced = ok ? old : next;
    if (displaced) xl6SessionDropHooks(displaced);
    return ended && ok;
}

void xl6SessionDropStrategy(XL6SessionStrategy* slot)
{
    XL6SessionCallbackOwner owner = slot->owner;
    if (!--slot->writers) xrtFree(slot);
    xerror* previous = xrtTakeError();
    (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

/* The compiler owns the incoming descriptor and owner on its stack.
 * Publish a separate immutable copy and trace one held edge per writer. */
bool xl6SessionSetStrategy(xllm_session* writer, const xllm_compaction_ops* ops, const XL6SessionCallbackOwner* owner)
{
    XL6SessionStrategy* old = xl6SessionStrategyOf(writer);
    XL6SessionStrategy* next = NULL;
    if (owner) {
        if (!ops || !ops->pUserData || !owner->reference.Data || !owner->Hold || !owner->Drop) {
            xrtSetErrorKind(XERR_ARGUMENT);
            return false;
        }
        next = xrtMalloc(sizeof(*next));
        if (!next) {
            xrtSetErrorKind(XERR_MEMORY);
            return false;
        }
        if (!owner->Hold(owner->reference.Data)) {
            xrtFree(next);
            return false;
        }
        *next = (XL6SessionStrategy){.ops.table = *ops, .owner = *owner, .writers = 1};
    }
    if (!old && !next) return xl6SessionNativeSetOps(writer, NULL);
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        if (next) xl6SessionDropStrategy(next);
        return false;
    }
    bool ok = xl6SessionNativeSetOps(writer, next ? &next->ops : NULL);
    bool ended = xrtOwnershipScopeEnd(&mutation);
    XL6SessionStrategy* displaced = ok ? old : next;
    if (displaced) xl6SessionDropStrategy(displaced);
    return ended && ok;
}

static bool traceSession(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6SessionCallbacks* slot = xl6SessionCallbacksOf(raw);
    const XL6SessionStrategy* strategy = xl6SessionStrategyOf(raw);
    XL6SessionDriver driver = xl6SessionGetDriver(raw);
    return xl6XllmTraceClient(driver.client, visit, context) &&
           (!driver.test || visit(driver.test->owner.reference, context)) &&
           (!slot || visit(slot->owner.reference, context)) &&
           (!strategy || visit(strategy->owner.reference, context));
}

static bool destroySession(void* raw)
{
    xl6SessionRelease(raw);
    return true;
}

static bool destroyRecord(void* raw)
{
    xrtFree(raw);
    return true;
}

void xl6SessionClearStyle(xllm_session_config* config)
{
    if (config->sSummaryStyle) xrtFree((void*)config->sSummaryStyle);
    config->sSummaryStyle = NULL;
}

void xl6SessionClearPath(xllm_session_config* config)
{
    if (config->sSnapshotPath) xrtFree((void*)config->sSnapshotPath);
    config->sSnapshotPath = NULL;
}

static bool destroyConfig(void* raw)
{
    xl6SessionClearStyle(raw);
    xl6SessionClearPath(raw);
    xrtFree(raw);
    return true;
}

/* Avoid reading mutable writer state, including bInHook, until the
 * worker has released the single-writer loan. */
static bool sessionAvailable(void* raw)
{
    if (!xl6SessionWorkerActive(raw)) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static bool sessionClose(void* raw)
{
    return sessionAvailable(raw) && xl6SessionCanClose(raw);
}

static bool beginSessionCall(void* raw, void* storage)
{
    (void)storage;
    return sessionAvailable(raw);
}

static bool endSessionCall(void* storage)
{
    (void)storage;
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6SessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.session", .watchAlignment = 1, .callAlignment = 1,
    .callBytes = 1, .CallBegin = beginSessionCall, .CallEnd = endSessionCall,
    .TraceRaw = traceSession, .RequestClose = sessionClose,
    .Destroy = destroySession, .DestroyUnadopted = destroySession
};

const XL6_ForeignViewDescriptorV1 xl6SessionConfigPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.config", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyConfig, .DestroyUnadopted = destroyConfig
};

const XL6_ForeignViewDescriptorV1 xl6SessionBudgetPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.budget", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

const XL6_ForeignViewDescriptorV1 xl6SessionStatsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.stats", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

/* Only config records owned by this package store such pointers. */
static char* copyText(const char* text, size_t length)
{
    if (length == SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return NULL;
    }
    char* copy = xrtMalloc(length + 1);
    if (!copy) {
        xrtSetErrorKind(XERR_MEMORY);
        return NULL;
    }
    if (length) memcpy(copy, text, length);
    copy[length] = 0;
    return copy;
}

static bool replaceText(const char** slot, xstrview text)
{
    if (text.Size && (!text.Data || memchr(text.Data, 0, text.Size))) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    char* copy = copyText(text.Data, text.Size);
    if (!copy) return false;
    if (*slot) xrtFree((void*)*slot);
    *slot = copy;
    return true;
}

bool xl6SessionStyleCopy(xllm_session_config* config, xstrview text)
{
    return replaceText(&config->sSummaryStyle, text);
}

bool xl6SessionPathCopy(xllm_session_config* config, xstrview text)
{
    return replaceText(&config->sSnapshotPath, text);
}

/* Upstream validates first, then calls ConfigInit, clearing both text fields. */
bool xl6SessionConfigFromProfile(xllm_session_config* config, const xllm_model_profile* profile, xllm_error* error)
{
    const char* style = config->sSummaryStyle;
    const char* path = config->sSnapshotPath;
    if (!xllmSessionConfigInitFromProfile(config, profile, error)) return false;
    if (style) xrtFree((void*)style);
    if (path) xrtFree((void*)path);
    return true;
}

/* GetConfig borrows the two strings. Commit independently owned copies together. */
static inline int copyConfigStrings(xllm_session_config* config, xllm_session_config* output)
{
    if (config->sSummaryStyle) {
        config->sSummaryStyle = copyText(config->sSummaryStyle, strlen(config->sSummaryStyle));
        if (!config->sSummaryStyle) return 0;
    }
    if (config->sSnapshotPath) {
        config->sSnapshotPath = copyText(config->sSnapshotPath, strlen(config->sSnapshotPath));
        if (!config->sSnapshotPath) {
            xl6SessionClearStyle(config);
            return 0;
        }
    }
    xl6SessionClearStyle(output);
    xl6SessionClearPath(output);
    *output = *config;
    return 1;
}

int xl6SessionCopyConfig(const xllm_session* session, xllm_session_config* output, bool* found)
{
    xllm_session_config config;
    *found = xllmSessionGetConfig(session, &config);
    if (!*found) return 1;
    return copyConfigStrings(&config, output);
}

int xl6SnapshotCopyConfig(const xllm_session_snapshot* snapshot, xllm_session_config* output, bool* found)
{
    xllm_session_config config;
    *found = xllmSessionSnapshotGetConfig(snapshot, &config);
    if (!*found) return 1;
    return copyConfigStrings(&config, output);
}

static bool releaseSnapshot(void* raw)
{
    xllmSessionSnapshotRelease(raw);
    return true;
}

/* Each owner holds one upstream reference. Published snapshots have no
 * references to the writer, callbacks, runtime handles or mutable targets. */
const XL6_ForeignViewDescriptorV1 xl6SnapshotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.snapshot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseSnapshot, .DestroyUnadopted = releaseSnapshot,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6SessionRestoreOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.restore-options", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

/* Bind both borrowed fields only for this synchronous restore. Keep the
 * original defaults and avoid a local copy if neither field was supplied. */
int xl6SessionRestore(const void* snapshot, size_t snapshotSize, const void* journal, size_t journalSize,
                      xllm_error* issue, xvalue* token, const xllm_session_restore_options* options,
                      const xllm_session_config* initial, xllm_session** output)
{
    if (!initial && !token) {
        *output = xllmSessionRestore(snapshot, snapshotSize, journal, journalSize, options, issue);
        xl6SessionStorageResult(*output != NULL, issue);
        return 0;
    }
    xllm_session_restore_options local;
    if (options) local = *options;
    else xllmSessionRestoreOptionsInit(&local);
    local.pConfigIfNew = initial;
    XL6_NativeHandleAccessV1 access = {0};
    *output = NULL;
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
        local.pCancel = access.raw;
    }
    xllm_session* result = xllmSessionRestore(snapshot, snapshotSize, journal, journalSize, &local, issue);
    xl6SessionStorageResult(result != NULL, issue);
    if (token && !xl6NativeHandleAccessEndV1(&access)) {
        if (result) xllmSessionDestroy(result);
        return -1;
    }
    *output = result;
    return 0;
}

/* The full diagnostic is several KiB. Materialize it on the failure path
 * only, and preserve any unrelated runtime error. */
void xl6SessionMatchJournalError(const xllm_session* session, const xerror* error)
{
    xllm_error issue;
    if (xllmSessionGetLastPersistenceError(session, &issue) &&
        issue.tCause.eDomain == XLLM_ERROR_DOMAIN_RESOURCE &&
        issue.tCause.iRuntimeKind == (int32_t)xrtErrorKind(error) &&
        issue.tCause.iRuntimeCode == xrtErrorCode(error) &&
        issue.tCause.iSystemCode == xrtErrorSystemCode(error)) xrtClearError();
}

static bool destroyCompaction(void* raw)
{
    xl6SessionDestroyCompaction(raw);
    return true;
}

static bool destroyNormalizedSummary(void* raw)
{
    xl6SessionFreeSummary(raw);
    return true;
}

static bool beginCompactionCall(void* raw, void* scope)
{
    (void)scope;
    return xl6CompactionCanCall(raw);
}

static bool endCompactionCall(void* scope)
{
    (void)scope;
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6CompactionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.compaction", .watchAlignment = 1, .callAlignment = 1,
    .callBytes = 1, .CallBegin = beginCompactionCall, .CallEnd = endCompactionCall,
    .RequestClose = xl6CompactionCanCall,
    .Destroy = destroyCompaction, .DestroyUnadopted = destroyCompaction
};

const XL6_ForeignViewDescriptorV1 xl6NormalizedSummaryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.normalized-summary", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyNormalizedSummary, .DestroyUnadopted = destroyNormalizedSummary
};

const XL6_ForeignViewDescriptorV1 xl6CompactionQualityPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.compaction-quality", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

bool xl6ToolSetText(xllm_executor_result* output, xstrview text)
{
    const char* value = output->sContent;
    if (!replaceText(&value, text)) return false;
    output->sContent = (char*)value;
    return true;
}

void xl6ToolClearImage(xllm_executor_result* output)
{
    if (output->pImageBytes) xrtFree((void*)output->pImageBytes);
    output->pImageBytes = NULL;
    output->iImageSize = 0;
    output->sImageMime = NULL;
}

bool xl6ToolSetImage(xllm_executor_result* output, const uint8_t* bytes, size_t size, xstrview mime)
{
    if (!size || !bytes || !mime.Size || !mime.Data || memchr(mime.Data, 0, mime.Size)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    if (size == SIZE_MAX || mime.Size > SIZE_MAX - size - 1) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    unsigned char* copy = xrtMalloc(size + mime.Size + 1);
    if (!copy) {
        xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    memcpy(copy, bytes, size);
    memcpy(copy + size, mime.Data, mime.Size);
    copy[size + mime.Size] = 0;
    xl6ToolClearImage(output);
    output->pImageBytes = copy;
    output->iImageSize = size;
    output->sImageMime = (const char*)(copy + size);
    return true;
}

void xl6RunSummaryRelease(xllm_run_summary* summary)
{
    if (summary) {
        XL6SessionRunSummary* result = (XL6SessionRunSummary*)summary;
        if (result->transportError) xrtErrorFree(result->transportError);
        xllmRunSummaryUnit(summary);
        xrtFree(summary);
    }
}

static bool traceRunSummary(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6SessionRunSummary* item = raw;
    return !item->transportError || visit(xrtErrorOwnership(item->transportError), context);
}

static bool destroyRunSummary(void* raw)
{
    xl6RunSummaryRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RunSummaryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.run-summary", .watchAlignment = 1, .callAlignment = 1,
    .TraceRaw = traceRunSummary, .Destroy = destroyRunSummary, .DestroyUnadopted = destroyRunSummary
};

const XL6_ForeignViewDescriptorV1 xl6RunOptionsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.run-policy", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

int xl6SessionRunWithStream(xllm_session* writer, xllm_error* issue, xvalue* token, const XL6SessionRunInput* input,
    const xllm_run_policy* options, xllm_run_summary** output, const xllm_stream_callbacks* callbacks)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    if (token) {
        xvalue* handle = xrtValueObjectGet(token, XRT_STR_LITERAL("handle"));
        if (!xl6NativeHandleAccessBeginV1(handle, xl6CancellationTokenHandlePolicyV1Get(),
                XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    }
    XL6SessionRunSummary* result = xrtMalloc(sizeof(*result));
    if (!result) {
        if (token) (void)xl6NativeHandleAccessEndV1(&access);
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    XL6XllmOperation operation;
    xl6XllmEnter(&operation, xl6SessionGetDriver(writer).client, writer);
    result->status = xl6SessionNativeRunEvents(writer, input, callbacks, options, token ? access.raw : NULL, &result->summary, issue);
    result->transportError = xl6XllmTakeInterruption(result->status);
    xl6XllmLeave(&operation);
    const xerror* error = xrtGetError();
    if (error) xl6SessionMatchJournalError(writer, error);
    if (token && !xl6NativeHandleAccessEndV1(&access)) {
        xl6RunSummaryRelease(&result->summary);
        return -1;
    }
    *output = &result->summary;
    return 0;
}
