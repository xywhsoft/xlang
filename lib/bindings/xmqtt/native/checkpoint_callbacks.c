#include "xmqtt_online_checkpoint_internal.h"
#include <__xl_runtime/xl_foreign_error.h>

struct XL6XmqttCheckpointCut {
    xmqttstorecheckpointcut* native;
    XL6XmqttCheckpointCall* call;
    xlir_fs_file* candidateFile;
    bool published;
};

struct XL6XmqttCheckpointPreparation {
    XL6XmqttCheckpointCut* cut;
    const xmqttjournalinfo* current;
    xmqttjournal* candidate;
    xlir_fs_file* file;
    bool fence;
};

struct XL6XmqttCheckpointSelection {
    const xmqttjournalinfo* candidate;
    xmqttjournaleffect effect;
};

static xmqttjournalstatus checkpointError(xerrkind kind, cstr message)
{
    xrtSetErrorInfo(kind, "xlang.xmqtt.checkpoint", 1, message);
    return kind == XERR_STATE ? XMQTT_JOURNAL_STATE : XMQTT_JOURNAL_ERROR;
}

static void checkpointReady(void* data) { (void)data; }

void xl6XmqttCheckpointRelease(void* data)
{
    XL6XmqttCheckpointCall* call = data;
    // XRT has already put the worker diagnostic in the immutable result.
    // Drop must not mistake that diagnostic for a closure cleanup failure.
    xerror* saved = xrtTakeError();
    (void)call->owner.Drop(call->owner.reference.Data);
    xrtFree(call);
    xrtSetErrorTake(saved);
}

static bool traceCallback(const void* data, xrtownershipvisitor visit, void* context)
{
    const XL6XmqttCheckpointCall* call = data;
    return visit(call->owner.reference, context);
}

XL6XmqttCheckpointCall* xl6XmqttCheckpointHold(XL6XmqttCheckpointApply apply, void* data,
    const XL6XmqttCheckpointOwner* owner)
{
    if (!apply || !owner || !owner->reference.Data || !owner->reference.Ops || !owner->Hold || !owner->Drop) {
        checkpointError(XERR_ARGUMENT, "checkpoint requires an owned Apply callback");
        return NULL;
    }
    XL6XmqttCheckpointCall* call = xrtCalloc(1, sizeof(*call));
    if (!call) return NULL;
    // The writer's physical lifetime pins these callbacks. The owned language
    // record is immutable and Drop handles its own ownership mutation scopes.
    if (!xrtFutureWatchInitPhased(&call->watch, checkpointReady, xl6XmqttCheckpointRelease, call, traceCallback) ||
        !owner->Hold(owner->reference.Data)) {
        xrtFree(call);
        return NULL;
    }
    call->apply = apply;
    call->data = data;
    call->owner = *owner;
    return call;
}

xfuturewatchresult xl6XmqttCheckpointWatch(XL6XmqttCheckpointCall* call, xfuture* future)
{
    return xrtFutureWatchAdd(future, &call->watch);
}

xmqttjournalstatus xl6XmqttCheckpointApplyCut(xmqttstorecheckpointcut* native, uint64 currentBytes,
    uint64 currentDataBytes, void* data, uint64 user)
{
    XL6XmqttCheckpointCall* call = data;
    xl6_error_scope errors;
    if (!xl6ErrorScopeBegin(&errors)) return XMQTT_JOURNAL_ERROR;
    // The preceding native Apply has returned and its journal has been retired.
    xlir_fs_file_drop(*call->retiredFile);
    *call->retiredFile = NULL;

    XL6XmqttCheckpointCut cut = {.native = native, .call = call};
    xmqttjournalstatus status = call->apply(&cut, currentBytes, currentDataBytes, user, call->data);
    if (cut.published) {
        *call->retiredFile = *call->currentFile;
        *call->currentFile = cut.candidateFile;
    } else {
        *call->retiredFile = cut.candidateFile;
    }
    // XRT still needs both handles after Apply returns. A subsequent Apply or
    // physical writer destruction releases the file that XRT does not keep.
    xerror* nativeError = xrtTakeError();
    xl6_error_result outcome = xl6ErrorScopeEnd(&errors);
    if (!outcome.ok) {
        xrtErrorFree(nativeError);
        xrtSetErrorTake(outcome.error);
        return XMQTT_JOURNAL_ERROR;
    }
    xrtErrorFree(outcome.error);
    if (status < XMQTT_JOURNAL_EMPTY) xrtSetErrorTake(nativeError);
    else xrtErrorFree(nativeError);
    return status;
}

xmqttjournalstatus xl6XmqttCheckpointMeasure(XL6XmqttCheckpointCut* cut, uint64* bytes)
{
    return xmqttStoreCheckpointMeasure(cut->native, bytes);
}

xmqttjournalstatus xl6XmqttCheckpointStageSelected(XL6XmqttCheckpointCut* cut)
{
    if (!cut->call->selector) return checkpointError(XERR_STATE, "checkpoint has no attached selector");
    return xmqttStoreCheckpointStage(cut->native, mqttExamplePrepareCheckpoint, cut->call->selector);
}

xmqttjournalstatus xl6XmqttCheckpointPublishSelected(XL6XmqttCheckpointCut* cut)
{
    if (!cut->call->selector) return checkpointError(XERR_STATE, "checkpoint has no attached selector");
    return xmqttStoreCheckpointPublish(cut->native, mqttExampleSelectCheckpoint, cut->call->selector);
}

int xl6XmqttCheckpointCurrent(const XL6XmqttCheckpointPreparation* preparation, xmqttjournalinfo* output)
{
    *output = *preparation->current;
    return 1;
}

bool xl6XmqttCheckpointOpenCandidate(XL6XmqttCheckpointPreparation* preparation, xvalue* file,
    const XL6XmqttJournalConfig* config, xbytesview binding)
{
    if (preparation->candidate) {
        checkpointError(XERR_STATE, "checkpoint already has a prepared candidate");
        return false;
    }
    xlir_fs_file* candidate = xl6XmqttRetainFile(file);
    if (!candidate) return false;
    if (candidate->file == (*preparation->cut->call->currentFile)->file) {
        xlir_fs_file_drop(candidate);
        checkpointError(XERR_STATE, "checkpoint requires a different candidate file");
        return false;
    }
    xmqttjournalconfig native = xl6XmqttJournalNativeConfig(config, binding);
    if (xmqttJournalCreate(candidate->file, &native, &preparation->candidate) != XMQTT_JOURNAL_DONE) {
        xlir_fs_file_drop(candidate);
        return false;
    }
    preparation->file = candidate;
    return true;
}

void xl6XmqttCheckpointFence(XL6XmqttCheckpointPreparation* preparation)
{
    preparation->fence = true;
}

typedef struct {
    XL6XmqttCheckpointCut* cut;
    XL6XmqttCheckpointPrepare call;
    void* data;
} Prepare;

static xmqttjournalstatus prepareCandidate(void* raw, uint64 generation, const xmqttjournalinfo* current,
    xmqttjournal** candidate, bool* fence)
{
    const Prepare* prepare = raw;
    XL6XmqttCheckpointPreparation preparation = {.cut = prepare->cut, .current = current};
    xmqttjournalstatus status = prepare->call(&preparation, generation, prepare->data);
    *fence = preparation.fence;
    if (status == XMQTT_JOURNAL_DONE) {
        *candidate = preparation.candidate;
        prepare->cut->candidateFile = preparation.file;
    } else {
        xerror* cause = xrtTakeError();
        if (preparation.candidate) (void)xmqttJournalDestroy(preparation.candidate);
        xlir_fs_file_drop(preparation.file);
        if (cause) xrtSetErrorTake(cause);
    }
    return status;
}

xmqttjournalstatus xl6XmqttCheckpointStage(XL6XmqttCheckpointCut* cut, XL6XmqttCheckpointPrepare prepare, void* data)
{
    if (cut->call->selector) return checkpointError(XERR_STATE, "use the attached selector to prepare this writer's journal");
    Prepare context = {cut, prepare, data};
    return xmqttStoreCheckpointStage(cut->native, prepareCandidate, &context);
}

int xl6XmqttCheckpointCandidateInfo(const XL6XmqttCheckpointSelection* selection, xmqttjournalinfo* output)
{
    *output = *selection->candidate;
    return 1;
}

void xl6XmqttCheckpointSetEffect(XL6XmqttCheckpointSelection* selection, xmqttjournaleffect effect)
{
    selection->effect = effect;
}

typedef struct {
    XL6XmqttCheckpointCut* cut;
    XL6XmqttCheckpointSelect call;
    void* data;
} Select;

static xmqttjournalstatus publishCandidate(void* raw, uint64 generation, const xmqttjournalinfo* candidate,
    xmqttjournaleffect* effect)
{
    const Select* select = raw;
    XL6XmqttCheckpointSelection selection = {.candidate = candidate};
    xmqttjournalstatus status = select->call(&selection, generation, select->data);
    *effect = selection.effect;
    select->cut->published = selection.effect == XMQTT_JOURNAL_COMMITTED;
    return status;
}

xmqttjournalstatus xl6XmqttCheckpointPublish(XL6XmqttCheckpointCut* cut, XL6XmqttCheckpointSelect select, void* data)
{
    if (cut->call->selector) return checkpointError(XERR_STATE, "use the attached selector to publish this writer's journal");
    Select context = {cut, select, data};
    return xmqttStoreCheckpointPublish(cut->native, publishCandidate, &context);
}
