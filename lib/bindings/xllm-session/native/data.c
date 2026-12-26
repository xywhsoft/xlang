#include "xlang_xllm_session_data.h"
#include <__xl_runtime/xl6_native_handle.h>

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
    return (!slot || visit(slot->owner.reference, context)) &&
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


static bool destroyConfig(void* raw)
{
    xl6SessionClearStyle(raw);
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

/* One allocation sized for the requested capacities. The ledger copies
 * only the populated prefix of each array before the append returns. */
typedef struct XL6ResultRef {
    xllm_session_result_ref value;
    size_t assetLimit;
    size_t deliveryLimit;
} XL6ResultRef;

const XL6_ForeignViewDescriptorV1 xl6ResultRefPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xllm-session.result-ref", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecord, .DestroyUnadopted = destroyRecord
};

void xl6ResultRefClear(xllm_session_result_ref* value)
{
    XL6ResultRef* owner = (XL6ResultRef*)value;
    xllm_session_asset* assets = (xllm_session_asset*)(owner + 1);
    memset(value, 0, sizeof(*value));
    if (owner->assetLimit) value->pAssets = assets;
    if (owner->deliveryLimit)
        value->pDeliveries = (xllm_session_delivery*)(assets + owner->assetLimit);
}

int xl6ResultRefOpen(size_t assets, size_t deliveries, xllm_session_result_ref** output)
{
    *output = NULL;
    if (assets > XLLM_SESSION_MAX_RESULT_ASSETS || deliveries > XLLM_SESSION_MAX_DELIVERIES) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6ResultRef* owner = xrtMalloc(sizeof(*owner) + assets * sizeof(xllm_session_asset) +
                                  deliveries * sizeof(xllm_session_delivery));
    if (!owner) {
        xrtSetErrorKind(XERR_MEMORY);
        return -1;
    }
    owner->assetLimit = assets;
    owner->deliveryLimit = deliveries;
    xl6ResultRefClear(&owner->value);
    *output = &owner->value;
    return 0;
}

void xl6ResultRefDrop(xllm_session_result_ref* value)
{
    xrtFree(value);
}

static bool validDigest(xstrview text)
{
    if (text.Size != 64 || !text.Data) return false;
    for (size_t i = 0; i < text.Size; ++i) {
        unsigned char c = text.Data[i];
        if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
    }
    return true;
}

static bool setResultSource(xllm_session_result_ref* value, xstrview id, uint64_t base,
                             uint64_t start, uint64_t length)
{
    if (value->iDeliveryCount || !validDigest(id)) return false;
    memcpy(value->sSourceId, id.Data, 64);
    value->sSourceId[64] = 0;
    value->uBaseSequence = base;
    value->uBodyStart = start;
    value->uBodyBytes = length;
    return true;
}

bool xl6ResultRefSource(xllm_session_result_ref* value, xstrview id, uint64_t start, uint64_t length)
{
    return length && length <= UINT64_MAX - start && setResultSource(value, id, 0, start, length);
}

bool xl6ResultRefLink(xllm_session_result_ref* value, xstrview id, uint64_t sequence)
{
    return sequence && setResultSource(value, id, sequence, 0, 0);
}

bool xl6ResultRefAsset(xllm_session_result_ref* value, xstrview key, xstrview hash, uint64_t bytes)
{
    if (value->iAssetCount >= ((XL6ResultRef*)value)->assetLimit ||
        !key.Data || !key.Size || key.Size >= sizeof(value->pAssets->sKey) ||
        memchr(key.Data, 0, key.Size) || !validDigest(hash) || !xrtUtf8Valid(key, NULL)) return false;
    for (size_t i = 0; i < value->iAssetCount; ++i) {
        const char* existing = value->pAssets[i].sKey;
        if (strlen(existing) == key.Size && !memcmp(existing, key.Data, key.Size)) return false;
    }
    xllm_session_asset* slot = (xllm_session_asset*)value->pAssets + value->iAssetCount;
    memset(slot, 0, sizeof(*slot));
    memcpy(slot->sKey, key.Data, key.Size);
    memcpy(slot->sSha256, hash.Data, 64);
    slot->uBytes = bytes;
    ++value->iAssetCount;
    return true;
}

/* A single attachment only needs storage until the journaled append
 * returns. Use the same validation and copying path as ResultRef.addAsset. */
bool xl6SessionAddReferenceAsset(xllm_session* session, uint64_t turn, const char* source,
                                 const char* text, xstrview key, xstrview hash, uint64_t bytes)
{
    xllm_session_asset asset;
    XL6ResultRef owner = {0};
    owner.assetLimit = 1;
    owner.value.pAssets = &asset;
    return xl6ResultRefAsset(&owner.value, key, hash, bytes) &&
           xl6SessionAddReference(session, turn, source, text, &owner.value);
}

bool xl6ResultRefDelivery(xllm_session_result_ref* value, xstrview id, uint64_t task, bool issued)
{
    if (value->iDeliveryCount >= ((XL6ResultRef*)value)->deliveryLimit ||
        value->sSourceId[0] || !task || !validDigest(id)) return false;
    for (size_t i = 0; i < value->iDeliveryCount; ++i)
        if (!memcmp(value->pDeliveries[i].sId, id.Data, 64)) return false;
    xllm_session_delivery* slot = (xllm_session_delivery*)value->pDeliveries + value->iDeliveryCount;
    memset(slot, 0, sizeof(*slot));
    memcpy(slot->sId, id.Data, 64);
    slot->uTaskId = task;
    slot->bIssued = issued;
    ++value->iDeliveryCount;
    return true;
}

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

/* Upstream validates first, then calls ConfigInit, clearing the summary style. */
bool xl6SessionConfigFromProfile(xllm_session_config* config, const xllm_model_profile* profile, xllm_error* error)
{
    const char* style = config->sSummaryStyle;
    if (!xllmSessionConfigInitFromProfile(config, profile, error)) return false;
    if (style) xrtFree((void*)style);
    return true;
}

/* GetConfig borrows the style. Copy it before replacing the destination. */
static inline int copyConfigStrings(xllm_session_config* config, xllm_session_config* output)
{
    if (config->sSummaryStyle) {
        config->sSummaryStyle = copyText(config->sSummaryStyle, strlen(config->sSummaryStyle));
        if (!config->sSummaryStyle) return 0;
    }
    xl6SessionClearStyle(output);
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
