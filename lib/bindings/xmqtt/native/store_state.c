#include "xlang_xmqtt_store_state.h"
#include "xmqtt_journal_internal.h"

struct XL6XmqttStoreRecovery {
    xerror* error;
    xmqttstorestatus status;
    bool active, hasStatus, failed;
};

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

static bool destroyState(void* raw)
{
    xmqttStoreStateDestroy(raw);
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

/* Recovery publishes only immutable entries and has no retained File, Journal
 * or language references. Each foreign call pins the entire unique state. */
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
    if (!journal->native || journal->active) return recoveryError("MQTT store recovery needs an idle, attached journal");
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
    const XL6XmqttStoreStateConfig* config, xbytesview binding, xbytesview clientId, xmqttstorestate** output)
{
    xerror* previous;
    if (!begin(recovery, &previous)) return -1;
    *output = NULL;
    if (!beginReplay(journal)) return finish(recovery, previous, XMQTT_STORE_STATE_ERROR);
    xmqttstorestateconfig prepared = nativeConfig(config, binding, clientId);
    xmqttstorestatus status = xmqttStoreStateRecover(journal->native, &prepared, output);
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

int xl6XmqttStoreStateInfo(const xmqttstorestate* state, XL6XmqttStoreStateInfo* output)
{
    xmqttstorestateinfo native;
    if (!xmqttStoreStateInfo(state, &native)) return 0;
    *output = (XL6XmqttStoreStateInfo){native.Version, native.ClientId.Size, native.Epoch, native.LastKey,
        native.Transactions, native.Operations, native.ReplayBytes, native.LastWallMilliseconds,
        native.RemainingMilliseconds, native.HasSession, native.LiveAtCut, native.Outgoing, native.Incoming,
        native.Inbox, native.MemoryBytes, native.PeakMemoryBytes, native.BaseBytes};
    return 1;
}

xvalue* xl6XmqttStoreStateCopyClientId(const xmqttstorestate* state)
{
    xmqttstorestateinfo native;
    if (!xmqttStoreStateInfo(state, &native)) return NULL;
    return xrtValueBytes((xbytesview){(cbytes)native.ClientId.Data, native.ClientId.Size});
}

int xl6XmqttStoreStateView(const xmqttstorestate* state, xmqttstoreviewkind kind, size_t index, XL6XmqttStoreView* output)
{
    xmqttstoreview native;
    xmqttstorestatus status = xmqttStoreStateView(state, kind, index, &native);
    if (status == XMQTT_STORE_DONE) {
        *output = (XL6XmqttStoreView){native.Epoch, native.Key, native.Identifier, native.Qos, native.PubrecReason,
            native.Attempted, native.Sent, native.Pubrel, native.InboxPending, native.Wire.Size};
    }
    return status;
}

xvalue* xl6XmqttStoreStateCopyWire(const xmqttstorestate* state, xmqttstoreviewkind kind, size_t index)
{
    xmqttstoreview native;
    xmqttstorestatus status = xmqttStoreStateView(state, kind, index, &native);
    if (status == XMQTT_STORE_DONE) return xrtValueBytes(native.Wire);
    return status == XMQTT_STORE_EMPTY ? xrtValueNull() : NULL;
}
