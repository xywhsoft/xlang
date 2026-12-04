#include "xmqtt_store_state_internal.h"
#include "xmqtt_journal_internal.h"

struct XL6XmqttStoreRecovery {
    xerror* error;
    xmqttstorestatus status;
    bool active, hasStatus, failed;
};

struct XL6XmqttStoreState {
    xatomic32 readers;
    xmqttstorestate* native;
    void (*drop)(xmqttstorestate*);
};

#if defined(XMQTT_FEATURE_XMQTT_STORE_WRITE)
#define STORE_STATE_TRANSFERRING (UINT32_MAX - 1)
#define STORE_STATE_TRANSFERRED UINT32_MAX
#endif

static bool recoveryError(cstr text)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.store_state", 1, text);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttStoreRecovery* recovery = raw;
    return !recovery->active || recoveryError("MQTT store recovery is active");
}

void xl6XmqttStoreRecoveryRollback(XL6XmqttStoreRecovery* recovery)
{
    xrtErrorFree(recovery->error);
    xrtFree(recovery);
}

static bool destroyRecovery(void* raw)
{
    xl6XmqttStoreRecoveryRollback(raw);
    return true;
}

void xl6XmqttStoreStateRollback(XL6XmqttStoreState* value)
{
    if (value->native) value->drop(value->native);
    xrtFree(value);
}

static bool destroyState(void* raw)
{
    xl6XmqttStoreStateRollback(raw);
    return true;
}

static bool destroyCheckpoint(void* raw)
{
    xmqttStoreCheckpointDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreRecoveryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_recovery", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRecovery, .RequestClose = allowClose
};

/* The view pins the capsule for the duration of each call. The reader counter
 * separately excludes native ownership transfer while a borrow is active. */
const XL6_ForeignViewDescriptorV1 xl6XmqttStoreStatePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_state", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyState, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreCheckpointPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_checkpoint", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyCheckpoint, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XmqttStoreRecoveryDefaults(XL6XmqttStoreStateConfig* output)
{
    xmqttstorestateconfig defaults;
    if (!xmqttStoreStateConfigInit(&defaults)) return 0;
    *output = (XL6XmqttStoreStateConfig){defaults.Size, defaults.Delta, defaults.Generation, defaults.WallMilliseconds,
        defaults.MaxTransactions, defaults.MaxOperations, defaults.MaxReplayBytes, defaults.MaxOutgoing,
        defaults.MaxIncoming, defaults.MaxInbox, defaults.MaxMemoryBytes};
    return 1;
}

int xl6XmqttStoreRecoveryOpen(XL6XmqttStoreRecovery** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

static bool begin(XL6XmqttStoreRecovery* recovery, xerror** previous)
{
    if (!allowClose(recovery)) return false;
    recovery->active = true;
    *previous = xrtTakeError();
    return true;
}

static int finish(XL6XmqttStoreRecovery* recovery, xerror* previous, xmqttstorestatus status)
{
    xerror* current = NULL;
    if (!xrtTrySwapErrorTake(previous, &current)) {
        current = xrtTakeError();
        xrtSetErrorTake(previous);
    }
    xrtErrorFree(recovery->error);
    recovery->error = current;
    recovery->status = status;
    recovery->hasStatus = true;
    recovery->failed = status < 0;
    recovery->active = false;
    return 0;
}

static bool beginReplay(XL6XmqttJournal* journal)
{
    if (!xl6XmqttJournalHasNative(journal) || journal->active)
        return recoveryError("MQTT store recovery needs an idle journal from the same provider");
    journal->active = true;
    journal->hasCurrent = false;
    return true;
}

static xmqttstorestateconfig nativeConfig(const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId)
{
    return (xmqttstorestateconfig){config->Size, config->Delta, binding, config->Generation,
        {(cstr)clientId.Data, clientId.Size}, config->WallMilliseconds, config->MaxTransactions,
        config->MaxOperations, config->MaxReplayBytes, config->MaxOutgoing, config->MaxIncoming,
        config->MaxInbox, config->MaxMemoryBytes};
}

int xl6XmqttStoreRecover(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* journal,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, XL6XmqttStoreState** output)
{
    xerror* previous;
    if (!begin(recovery, &previous)) return -1;
    *output = NULL;
    if (!beginReplay(journal)) return finish(recovery, previous, XMQTT_STORE_STATE_ERROR);
    XL6XmqttStoreState* value = xrtCalloc(1, sizeof(*value));
    xmqttstorestatus status = XMQTT_STORE_ERROR;
    if (value) {
        xrtAtomic32Init(&value->readers, 0);
        value->drop = xmqttStoreStateDestroy;
        xmqttstorestateconfig prepared = nativeConfig(config, binding, clientId);
        status = xmqttStoreStateRecover(journal->native, &prepared, &value->native);
        if (status == XMQTT_STORE_DONE) *output = value;
        else xl6XmqttStoreStateRollback(value);
    }
    journal->active = false;
    return finish(recovery, previous, status);
}

int xl6XmqttStoreCheckpointRecover(XL6XmqttStoreRecovery* recovery, XL6XmqttJournal* source,
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, xmqttstorecheckpoint** output)
{
    xerror* previous;
    if (!begin(recovery, &previous)) return -1;
    *output = NULL;
    if (!beginReplay(source)) return finish(recovery, previous, XMQTT_STORE_STATE_ERROR);
    xmqttstorestateconfig prepared = nativeConfig(config, binding, clientId);
    xmqttstorestatus status = xmqttStoreCheckpointRecover(source->native, &prepared, output);
    source->active = false;
    return finish(recovery, previous, status);
}

int xl6XmqttStoreRecoveryStatus(const XL6XmqttStoreRecovery* recovery, int* output)
{
    if (!recovery->hasStatus) return recoveryError("MQTT store recovery has no completed attempt");
    *output = recovery->status;
    return 1;
}

bool xl6XmqttStoreRecoveryRaiseError(XL6XmqttStoreRecovery* recovery)
{
    if (!allowClose(recovery)) return false;
    xerror* error = recovery->error;
    bool failed = recovery->failed;
    recovery->error = NULL;
    recovery->failed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}

const xmqttstorestate* xl6XmqttStoreStateReadBegin(XL6XmqttStoreState* value)
{
    if (value->drop != xmqttStoreStateDestroy) {
        recoveryError("MQTT store state belongs to another native provider");
        return NULL;
    }
#if defined(XMQTT_FEATURE_XMQTT_STORE_WRITE)
    uint32 readers = xrtAtomic32Load(&value->readers, XMEMORY_ACQUIRE);
    while (readers < STORE_STATE_TRANSFERRING - 1) {
        if (xrtAtomic32CompareExchange(&value->readers, &readers, readers + 1, XMEMORY_ACQUIRE, XMEMORY_ACQUIRE))
            return value->native;
    }
    recoveryError("MQTT store state is transferring, was transferred or has no free read slot");
    return NULL;
#else
    return value->native;
#endif
}

void xl6XmqttStoreStateReadEnd(XL6XmqttStoreState* value)
{
#if defined(XMQTT_FEATURE_XMQTT_STORE_WRITE)
    (void)xrtAtomic32FetchSub(&value->readers, 1, XMEMORY_RELEASE);
#else
    (void)value;
#endif
}

#if defined(XMQTT_FEATURE_XMQTT_STORE_WRITE)
xmqttstorestate* xl6XmqttStoreStateTransferBegin(XL6XmqttStoreState* value)
{
    if (value->drop != xmqttStoreStateDestroy) {
        recoveryError("MQTT store state belongs to another native provider");
        return NULL;
    }
    uint32 idle = 0;
    if (xrtAtomic32CompareExchange(&value->readers, &idle, STORE_STATE_TRANSFERRING, XMEMORY_ACQUIRE, XMEMORY_ACQUIRE))
        return value->native;
    recoveryError("MQTT store state transfer requires an idle, untransferred state");
    return NULL;
}

void xl6XmqttStoreStateTransferFinish(XL6XmqttStoreState* value, bool consumed)
{
    if (consumed) value->native = NULL;
    xrtAtomic32Store(&value->readers, consumed ? STORE_STATE_TRANSFERRED : 0, XMEMORY_RELEASE);
}
#endif

void xl6XmqttProjectStoreInfo(const xmqttstorestateinfo* native, XL6XmqttStoreStateInfo* output)
{
    *output = (XL6XmqttStoreStateInfo){native->Version, native->ClientId.Size, native->Epoch, native->LastKey,
        native->Transactions, native->Operations, native->ReplayBytes, native->LastWallMilliseconds,
        native->RemainingMilliseconds, native->HasSession, native->LiveAtCut, native->Outgoing, native->Incoming,
        native->Inbox, native->MemoryBytes, native->PeakMemoryBytes, native->BaseBytes};
}

void xl6XmqttProjectStoreView(const xmqttstoreview* native, XL6XmqttStoreView* output)
{
    *output = (XL6XmqttStoreView){native->Epoch, native->Key, native->Identifier, native->Qos, native->PubrecReason,
        native->Attempted, native->Sent, native->Pubrel, native->InboxPending, native->Wire.Size};
}

int xl6XmqttStoreStateInfo(XL6XmqttStoreState* value, XL6XmqttStoreStateInfo* output)
{
    const xmqttstorestate* state = xl6XmqttStoreStateReadBegin(value);
    if (!state) return 0;
    xmqttstorestateinfo native;
    bool ok = xmqttStoreStateInfo(state, &native);
    if (ok) xl6XmqttProjectStoreInfo(&native, output);
    xl6XmqttStoreStateReadEnd(value);
    return ok;
}

xvalue* xl6XmqttStoreStateCopyClientId(XL6XmqttStoreState* value)
{
    const xmqttstorestate* state = xl6XmqttStoreStateReadBegin(value);
    if (!state) return NULL;
    xmqttstorestateinfo native;
    xvalue* result = xmqttStoreStateInfo(state, &native) ?
        xrtValueBytes((xbytesview){(cbytes)native.ClientId.Data, native.ClientId.Size}) : NULL;
    xl6XmqttStoreStateReadEnd(value);
    return result;
}

int xl6XmqttStoreStateView(XL6XmqttStoreState* value, xmqttstoreviewkind kind, size_t index, XL6XmqttStoreView* output)
{
    const xmqttstorestate* state = xl6XmqttStoreStateReadBegin(value);
    if (!state) return XMQTT_STORE_STATE_ERROR;
    xmqttstoreview native;
    xmqttstorestatus status = xmqttStoreStateView(state, kind, index, &native);
    if (status == XMQTT_STORE_DONE) xl6XmqttProjectStoreView(&native, output);
    xl6XmqttStoreStateReadEnd(value);
    return status;
}

xvalue* xl6XmqttStoreStateCopyWire(XL6XmqttStoreState* value, xmqttstoreviewkind kind, size_t index)
{
    const xmqttstorestate* state = xl6XmqttStoreStateReadBegin(value);
    if (!state) return NULL;
    xmqttstoreview native;
    xmqttstorestatus status = xmqttStoreStateView(state, kind, index, &native);
    xvalue* result = status == XMQTT_STORE_DONE ? xrtValueBytes(native.Wire) : NULL;
    if (status == XMQTT_STORE_EMPTY) result = xrtValueNull();
    xl6XmqttStoreStateReadEnd(value);
    return result;
}
