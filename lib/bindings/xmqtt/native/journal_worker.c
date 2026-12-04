#include "xmqtt_journal_internal.h"
#include "xmqtt_worker_internal.h"

struct XL6XmqttWorker {
    bool active;
    xmqttjournalworker* native;
    XL6XmqttJournalPool* pool;
    xlir_fs_file* file;
};

static bool stateError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.worker", 1, message);
    return false;
}

/* Creator-thread owners have an initial active member. Guard their
 * backing slots against same-thread reentry from a native diagnostic hook. */
bool xl6XmqttCallScopeBegin(void* raw, void* storage)
{
    bool* active = raw;
    if (*active) return stateError("MQTT journal worker resource is already in use");
    *active = true;
    ((XL6XmqttCallScope*)storage)->active = active;
    return true;
}

bool xl6XmqttCallScopeEnd(void* storage)
{
    *(((XL6XmqttCallScope*)storage)->active) = false;
    return true;
}

bool xl6XmqttCallScopeBusy(const void* raw)
{
    const bool* active = raw;
    return *active;
}

bool xl6XmqttCallScopeAllowsClose(void* raw)
{
    return !xl6XmqttCallScopeBusy(raw) || stateError("MQTT journal worker resource is already in use");
}

int xl6XmqttJournalPoolAllocate(XL6XmqttJournalPool** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    if (!*output) return -1;
    (*output)->refs = 1;
    return 0;
}

void xl6XmqttJournalPoolRollback(XL6XmqttJournalPool* pool) { xrtFree(pool); }

bool xl6XmqttJournalPoolRelease(void* raw)
{
    XL6XmqttJournalPool* pool = raw;
    if (pool->refs > 1) {
        --pool->refs;
        return true;
    }
    if (pool->native && !xrtTaskPoolDestroy(pool->native)) return false;
    xl6XmqttJournalPoolRollback(pool);
    return true;
}

bool xl6XmqttJournalPoolStart(XL6XmqttJournalPool* pool, uint32 threads, size_t queueLimit, size_t stackSize)
{
    if (pool->native) return stateError("MQTT journal pool already started");
    xtaskpoolconfig config = {threads, queueLimit, stackSize};
    pool->native = xrtTaskPoolCreate(&config);
    return pool->native != NULL;
}

static bool started(const XL6XmqttJournalPool* pool)
{
    return pool->native || stateError("MQTT journal pool has not been started");
}

bool xl6XmqttJournalPoolStop(XL6XmqttJournalPool* pool)
{
    return started(pool) && xrtTaskPoolClose(pool->native);
}

bool xl6XmqttJournalPoolCancel(XL6XmqttJournalPool* pool)
{
    return started(pool) && xrtTaskPoolCancel(pool->native);
}

xwaitresult xl6XmqttJournalPoolWaitFor(XL6XmqttJournalPool* pool, int64 timeout)
{
    return started(pool) ? xrtTaskPoolWaitFor(pool->native, timeout) : XWAIT_ERROR;
}

int xl6XmqttWorkerDefaults(xmqttjournalworkerconfig* output) { return xmqttJournalWorkerConfigInit(output); }

int xl6XmqttWorkerAllocate(XL6XmqttWorker** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttWorkerRollback(XL6XmqttWorker* worker) { xrtFree(worker); }

static bool destroyWorker(void* raw)
{
    XL6XmqttWorker* worker = raw;
    if (worker->native) {
        if (!xmqttJournalWorkerDestroy(worker->native)) return false;
        worker->native = NULL;
        xlir_fs_file_drop(worker->file);
        worker->file = NULL;
    }
    if (worker->pool && !xl6XmqttJournalPoolRelease(worker->pool)) return false;
    xl6XmqttWorkerRollback(worker);
    return true;
}

bool xl6XmqttWorkerAttach(XL6XmqttWorker* worker, XL6XmqttJournalPool* pool, XL6XmqttJournal* journal,
    const xmqttjournalworkerconfig* config)
{
    if (worker->pool || journal->active || !xl6XmqttJournalHasNative(journal) || !pool->native)
        return stateError("MQTT worker attachment requires an empty worker, a journal and a started pool");
    if (journal->slot) return stateError("MQTT selector journals require a StoreWriter");
    if (pool->refs == SIZE_MAX) return stateError("MQTT journal pool reference limit reached");

    journal->active = true;
    bool accepted = xmqttJournalWorkerCreate(pool->native, journal->native, config, &worker->native);
    if (accepted) {
        ++pool->refs;
        worker->pool = pool;
        worker->file = xl6XmqttJournalTransfer(journal);
    }
    journal->active = false;
    return accepted;
}

static bool attached(const XL6XmqttWorker* worker)
{
    return worker->native || stateError("MQTT journal worker has no attached journal");
}

static void replaceFuture(XL6XmqttCommit* value, xfuture* newFuture)
{
    xfuture* old = value->future;
    value->future = newFuture;
    xrtFutureDestroy(old);
}

xmqttjournaladmission xl6XmqttWorkerAppend(XL6XmqttWorker* worker, xbytesview data, XL6XmqttCommit* slot,
    int64 timeout)
{
    xfuture* future = NULL;
    xerror* saved = xrtTakeError();
    xmqttjournaladmission status = attached(worker) ? xmqttJournalWorkerAppendAsync(worker->native, data, timeout, &future)
                                                   : XMQTT_JWORK_ERROR;
    return xl6XmqttCommitFinishAdmission(slot, saved, status, future);
}

xmqttjournaladmission xl6XmqttCommitFinishAdmission(XL6XmqttCommit* slot, xerror* saved,
    xmqttjournaladmission status, xfuture* future)
{
    xerror* current = NULL;
    if (!xrtTrySwapErrorTake(saved, &current)) {
        current = xrtTakeError();
        xrtSetErrorTake(saved);
    }
    xrtErrorFree(slot->admissionError);
    slot->rejectedWithError = status == XMQTT_JWORK_ERROR;
    slot->admissionError = slot->rejectedWithError ? current : NULL;
    if (!slot->rejectedWithError) xrtErrorFree(current);
    if (status == XMQTT_JWORK_ACCEPTED) replaceFuture(slot, future);
    return status;
}

int xl6XmqttWorkerInfo(XL6XmqttWorker* worker, xmqttjournalworkerinfo* result)
{
    return attached(worker) && xmqttJournalWorkerInfo(worker->native, result);
}

bool xl6XmqttWorkerStop(XL6XmqttWorker* worker)
{
    return attached(worker) && xmqttJournalWorkerClose(worker->native);
}

xwaitresult xl6XmqttWorkerWaitFor(XL6XmqttWorker* worker, int64 timeout)
{
    return attached(worker) ? xmqttJournalWorkerWaitFor(worker->native, timeout) : XWAIT_ERROR;
}

int xl6XmqttCommitAllocate(XL6XmqttCommit** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttCommitRollback(XL6XmqttCommit* value) { xrtFree(value); }

bool xl6XmqttCommitClear(XL6XmqttCommit* value)
{
    replaceFuture(value, NULL);
    xrtErrorFree(value->admissionError);
    value->admissionError = NULL;
    value->rejectedWithError = false;
    return true;
}

static bool destroyCommit(void* raw)
{
    xl6XmqttCommitClear(raw);
    xl6XmqttCommitRollback(raw);
    return true;
}

static bool hasFuture(const XL6XmqttCommit* value)
{
    return value->future || stateError("MQTT commit slot has no accepted submission");
}

bool xl6XmqttCommitRetainInto(XL6XmqttCommit* value, XL6XmqttCommit* output)
{
    if (!hasFuture(value)) return false;
    xfuture* retained = xrtFutureRef(value->future);
    if (!retained) return false;
    replaceFuture(output, retained);
    return true;
}

bool xl6XmqttCommitCancel(XL6XmqttCommit* value)
{
    return hasFuture(value) && xrtFutureCancel(value->future);
}

int xl6XmqttCommitState(XL6XmqttCommit* value, xfuturestate* result)
{
    if (!hasFuture(value)) return 0;
    *result = xrtFutureState(value->future);
    return 1;
}

xwaitresult xl6XmqttCommitWaitFor(XL6XmqttCommit* value, int64 timeout)
{
    return hasFuture(value) ? xrtFutureWaitFor(value->future, timeout) : XWAIT_ERROR;
}

const void* xl6XmqttCommitResolved(const XL6XmqttCommit* value)
{
    if (!hasFuture(value)) return NULL;
    xfutureresult result;
    if (!xrtFutureResult(value->future, &result)) return NULL;
    if (result.State == XFUTURE_RESOLVED && result.Value) return result.Value;
    xerror* error = result.Error ? xrtErrorRef(result.Error) : NULL;
    if (error) xrtSetErrorTake(error);
    else stateError("MQTT commit did not resolve to a native result");
    return NULL;
}

int xl6XmqttCommitPoll(XL6XmqttCommit* value, XL6XmqttCommitInfo* result)
{
    if (!value->future || xrtFutureState(value->future) == XFUTURE_PENDING) return 0;
    const xmqttcommitresult* native = xl6XmqttCommitResolved(value);
    if (!native) return -1;
    *result = (XL6XmqttCommitInfo){native->Status, native->AppendStatus, native->Effect, native->Sequence,
        native->AttemptSequence, native->AppendCalled, native->Data.Size, native->Cause != NULL};
    return 1;
}

xvalue* xl6XmqttCommitCopyPayload(XL6XmqttCommit* value)
{
    const xmqttcommitresult* result = xl6XmqttCommitResolved(value);
    return result ? xrtValueBytes(result->Data) : NULL;
}

bool xl6XmqttCommitRaiseCause(XL6XmqttCommit* value)
{
    const xmqttcommitresult* result = xl6XmqttCommitResolved(value);
    if (!result) return false;
    if (!result->Cause) return true;
    xerror* error = xrtErrorRef(result->Cause);
    if (error) xrtSetErrorTake(error);
    return false;
}

bool xl6XmqttCommitRaiseAdmissionError(XL6XmqttCommit* value)
{
    if (!value->rejectedWithError) return true;
    if (!value->admissionError) return stateError("MQTT worker admission failed without a diagnostic");
    xerror* error = xrtErrorRef(value->admissionError);
    if (error) xrtSetErrorTake(error);
    return false;
}

/* The legacy native pool and completion payloads have no registered owning
 * domain in xlang. A module scan must refuse live opaque resources. */
static bool tracePool(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttJournalPool* pool = raw;
    return !pool->native;
}

static bool traceWorker(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttWorker* worker = raw;
    return !worker->pool && !worker->file && !worker->native;
}

static bool traceCommit(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttCommit* commit = raw;
    return !commit->future && !commit->admissionError;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttJournalPoolPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.journal.pool", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = xl6XmqttJournalPoolRelease, .TraceRaw = tracePool,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
             XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

const XL6_ForeignViewDescriptorV1 xl6XmqttWorkerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.journal.worker", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = destroyWorker, .TraceRaw = traceWorker,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
             XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

const XL6_ForeignViewDescriptorV1 xl6XmqttCommitPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.journal.commit", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = destroyCommit, .TraceRaw = traceCommit,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
