#include "xmqtt_store_writer_internal.h"
#include "xmqtt_journal_internal.h"
#include "xmqtt_store_state_internal.h"
#include "xmqtt_worker_internal.h"
#include "xmqtt_online_checkpoint_internal.h"
#include "xmqtt_store_slot_internal.h"

struct XL6XmqttStoreWriter {
    bool active, clientBorrowed;
    xmqttstorewrite* native;
    XL6XmqttJournalPool* pool;
    xlir_fs_file* file;
    XL6XmqttStoreSlot* slot;
    xlir_fs_file* retiredFile;
    XL6XmqttCheckpointCall* deferredCheckpoints;
};

static bool stateError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.store_writer", 1, message);
    return false;
}

int xl6XmqttStoreWriterDefaults(xmqttstorewriteconfig* output) { return xmqttStoreWriteConfigInit(output); }

int xl6XmqttStoreWriterAllocate(XL6XmqttStoreWriter** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttStoreWriterRollback(XL6XmqttStoreWriter* writer) { xrtFree(writer); }

static bool destroy(void* raw)
{
    XL6XmqttStoreWriter* writer = raw;
    if (writer->native) {
        if (!xmqttStoreWriteDestroy(writer->native)) return false;
        writer->native = NULL;
        xlir_fs_file_drop(writer->file);
        writer->file = NULL;
        xlir_fs_file_drop(writer->retiredFile);
        writer->retiredFile = NULL;
    }
    while (writer->deferredCheckpoints) {
        XL6XmqttCheckpointCall* call = writer->deferredCheckpoints;
        writer->deferredCheckpoints = call->deferredNext;
        xl6XmqttCheckpointRelease(call);
    }
    if (writer->slot) {
        writer->slot->online = false;
        if (!xl6XmqttStoreSlotRelease(writer->slot)) return false;
        writer->slot = NULL;
    }
    if (writer->pool && !xl6XmqttJournalPoolRelease(writer->pool)) return false;
    xl6XmqttStoreWriterRollback(writer);
    return true;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttStoreWriter* writer = raw;
    return !writer->native && !writer->pool && !writer->file && !writer->slot &&
        !writer->retiredFile && !writer->deferredCheckpoints;
}

static bool requestClose(void* raw)
{
    XL6XmqttStoreWriter* writer = raw;
    return xl6XmqttCallScopeAllowsClose(raw) &&
        (!writer->clientBorrowed || stateError("close the MQTT client or reconnect controller before closing its store writer"));
}

const XL6_ForeignViewDescriptorV1 xl6XmqttStoreWriterPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.store_writer", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = destroy, .TraceRaw = trace,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = requestClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
             XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

bool xl6XmqttStoreWriterAttach(XL6XmqttStoreWriter* writer, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    XL6XmqttStoreState* state, const xmqttstorewriteconfig* config)
{
    if (writer->pool || journal->active || !xl6XmqttJournalHasNative(journal) || !pool->native)
        return stateError("MQTT writer attachment requires an empty writer, a journal from its provider and a started pool");
    if (pool->refs == SIZE_MAX) return stateError("MQTT journal pool reference limit reached");
    XL6XmqttStoreSlot* slot = journal->slot;
    if (slot && (slot->online || slot->active || !mqttExampleJournalSlotCanTransfer(slot->native, journal->native)))
        return stateError("MQTT writer attachment requires the selector's current journal");
    xmqttstorestate* native = xl6XmqttStoreStateTransferBegin(state);
    if (!native) return false;

    journal->active = true;
    bool consumed = xmqttStoreWriteCreate(pool->native, journal->native, native, config, &writer->native);
    xl6XmqttStoreStateTransferFinish(state, consumed);
    if (consumed) {
        ++pool->refs;
        writer->pool = pool;
        if (slot) {
            if (!mqttExampleJournalSlotDetach(slot->native, journal->native)) abort();
            slot->online = true;
            writer->slot = slot;
            journal->slot = NULL;
        }
        writer->file = xl6XmqttJournalTransfer(journal);
    }
    journal->active = false;
    return consumed;
}

static bool attached(const XL6XmqttStoreWriter* writer)
{
    return writer->native || stateError("MQTT store writer has no attached journal and state");
}

xmqttstorewrite* xl6XmqttStoreWriterClaimClient(XL6XmqttStoreWriter* writer)
{
    if (!attached(writer)) return NULL;
    if (writer->clientBorrowed) {
        stateError("MQTT store writer is already owned by a client");
        return NULL;
    }
    writer->clientBorrowed = true;
    return writer->native;
}

void xl6XmqttStoreWriterReleaseClient(XL6XmqttStoreWriter* writer)
{
    writer->clientBorrowed = false;
}

xmqttjournaladmission xl6XmqttStoreWriterAppend(XL6XmqttStoreWriter* writer, xbytesview data, XL6XmqttCommit* slot, int64 timeout)
{
    xerror* saved = xrtTakeError();
    xfuture* future = NULL;
    xmqttjournaladmission status = attached(writer) ? xmqttStoreWriteAppendAsync(writer->native, data, timeout, &future)
                                                   : XMQTT_JWORK_ERROR;
    return xl6XmqttCommitFinishAdmission(slot, saved, status, future);
}

xmqttjournaladmission xl6XmqttStoreWriterCheckpoint(XL6XmqttStoreWriter* writer, const mqttExampleCompactConfig* config,
    XL6XmqttCheckpointCommit* slot, int64 timeout)
{
    xerror* saved = xrtTakeError();
    xfuture* future = NULL;
    xmqttjournaladmission status = XMQTT_JWORK_ERROR;
    if (attached(writer)) {
        if (writer->slot) status = mqttExampleCompactAsync(writer->native, writer->slot->native, config, timeout, &future);
        else stateError("online MQTT checkpoint requires a writer attached through a selector");
    }
    return xl6XmqttCommitFinishAdmission(&slot->result, saved, status, future);
}

xmqttjournaladmission xl6XmqttStoreWriterCheckpointWith(XL6XmqttStoreWriter* writer, size_t scratch,
    size_t entries, uint64 user, XL6XmqttCheckpointApply apply, void* data, const XL6XmqttCheckpointOwner* owner,
    XL6XmqttCheckpointCommit* slot, int64 timeout)
{
    xerror* saved = xrtTakeError();
    XL6XmqttCheckpointCall* call = attached(writer) ? xl6XmqttCheckpointHold(apply, data, owner) : NULL;
    if (!call) return xl6XmqttCommitFinishAdmission(&slot->result, saved, XMQTT_JWORK_ERROR, NULL);

    call->selector = writer->slot ? writer->slot->native : NULL;
    call->currentFile = &writer->file;
    call->retiredFile = &writer->retiredFile;
    const xmqttstorecheckpointrequest request = {sizeof(request), scratch, entries, xl6XmqttCheckpointApplyCut, call, user};
    xfuture* future = NULL;
    xmqttjournaladmission status = xmqttStoreWriteCheckpointAsync(writer->native, &request, timeout, &future);
    if (status != XMQTT_JWORK_ACCEPTED) {
        xerror* admissionError = xrtTakeError();
        xl6XmqttCheckpointRelease(call);
        xrtSetErrorTake(admissionError);
    } else {
        xfuturewatchresult watch = xl6XmqttCheckpointWatch(call, future);
        if (watch == XFUTURE_WATCH_READY) xl6XmqttCheckpointRelease(call);
        // An accepted native request keeps its original result and lifetime even
        // if its observer is refused. Retire its owner after the writer stops.
        if (watch == XFUTURE_WATCH_ERROR) {
            call->deferredNext = writer->deferredCheckpoints;
            writer->deferredCheckpoints = call;
        }
    }
    return xl6XmqttCommitFinishAdmission(&slot->result, saved, status, future);
}

static bool snapshot(XL6XmqttStoreWriter* writer, xmqttstorewriteinfo* info)
{
    return attached(writer) && xmqttStoreWriteInfo(writer->native, info);
}

int xl6XmqttStoreWriterInfo(XL6XmqttStoreWriter* writer, XL6XmqttStoreWriterInfo* output)
{
    xmqttstorewriteinfo native;
    if (!snapshot(writer, &native)) return 0;
    output->Size = native.Size;
    output->ScratchBytes = native.ScratchBytes;
    output->Worker = native.Worker;
    xl6XmqttProjectStoreInfo(&native.State, &output->State);
    return 1;
}

xvalue* xl6XmqttStoreWriterCopyClientId(XL6XmqttStoreWriter* writer)
{
    xmqttstorewriteinfo native;
    if (!snapshot(writer, &native)) return NULL;
    return xrtValueBytes((xbytesview){(cbytes)native.State.ClientId.Data, native.State.ClientId.Size});
}

xmqttstorestatus xl6XmqttStoreWriterRead(XL6XmqttStoreWriter* writer, uint64 key, void* data, size_t capacity,
    XL6XmqttStoreView* view, size_t* required)
{
    if (!attached(writer)) return XMQTT_STORE_STATE_ERROR;
    xmqttstoreview native;
    xmqttstorestatus status = xmqttStoreWriteRead(writer->native, key, data, capacity, &native, required);
    if (status == XMQTT_STORE_DONE) xl6XmqttProjectStoreView(&native, view);
    return status;
}

bool xl6XmqttStoreWriterStop(XL6XmqttStoreWriter* writer)
{
    return attached(writer) && xmqttStoreWriteClose(writer->native);
}

xwaitresult xl6XmqttStoreWriterWaitFor(XL6XmqttStoreWriter* writer, int64 timeout)
{
    return attached(writer) ? xmqttStoreWriteWaitFor(writer->native, timeout) : XWAIT_ERROR;
}
