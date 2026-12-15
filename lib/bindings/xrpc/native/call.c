#include "xlang_xrpc_call.h"

/* XRT returns two independent owners. Reserve the observer before starting
 * either producer. No operation can read a partial batch tag, overwrite a
 * live Future, or publish an observer until Create succeeds. */
struct XL6RpcCallFuture {
    xatomicptr Observer; /* NULL = vacant, self = constructing, else xfuture* */
    bool Batch;
};

struct XL6RpcWakeSignal {
    xatomic32 References;
    xevent Event;
};

static bool destroyCall(void* raw)
{
    return xrpcCallDestroy(raw);
}

const XL6_ForeignViewDescriptorV1 xl6RpcCallPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.call", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyCall, .DestroyUnadopted = destroyCall
};

int xl6RpcWakeSignalAllocate(XL6RpcWakeSignal** output)
{
    *output = NULL;
    XL6RpcWakeSignal* signal = xrtMalloc(sizeof(*signal));
    if (!signal) return -1;
    xrtAtomic32Init(&signal->References, 1);
    if (!xrtEventInit(&signal->Event, true, false)) {
        xrtFree(signal);
        return -1;
    }
    *output = signal;
    return 0;
}

bool xl6RpcWakeSignalRetain(XL6RpcWakeSignal* signal)
{
    uint32 refs = xrtAtomic32Load(&signal->References, XMEMORY_RELAXED);
    while (refs != UINT32_MAX) {
        if (xrtAtomic32CompareExchange(&signal->References, &refs, refs + 1,
                XMEMORY_RELAXED, XMEMORY_RELAXED)) return true;
    }
    xrtSetErrorKind(XERR_RANGE);
    return false;
}

static bool releaseSignal(void* raw)
{
    XL6RpcWakeSignal* signal = raw;
    if (xrtAtomic32FetchSub(&signal->References, 1, XMEMORY_ACQ_REL) == 1) {
        if (!xrtEventUnit(&signal->Event)) {
            xrtAtomic32Store(&signal->References, 1, XMEMORY_RELEASE);
            return false;
        }
        xrtFree(signal);
    }
    return true;
}

void xl6RpcWakeSignalDrop(XL6RpcWakeSignal* signal)
{
    (void)releaseSignal(signal);
}

static void dropSignal(void* raw) { (void)releaseSignal(raw); }

/* Cancellation may still be unwinding after Destroy returns. Both callbacks
 * are native-only. Their one reference follows the producer's LAST drop. */
void xl6RpcWakeSignalSet(void* raw)
{
    XL6RpcWakeSignal* signal = raw;
    (void)xrtEventSet(&signal->Event);
}

bool xl6RpcWakeSignalReset(XL6RpcWakeSignal* signal)
{
    return xrtEventReset(&signal->Event);
}

int xl6RpcWakeSignalWaitFor(XL6RpcWakeSignal* signal, int64 timeout)
{
    return xrtEventWaitFor(&signal->Event, timeout);
}

const XL6_ForeignViewDescriptorV1 xl6RpcWakeSignalPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.wake", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseSignal, .DestroyUnadopted = releaseSignal,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6RpcCallFutureAllocate(XL6RpcCallFuture** output)
{
    *output = xrtMalloc(sizeof(**output));
    if (!*output) return -1;
    xrtAtomicPtrInit(&(*output)->Observer, NULL);
    return 0;
}

void xl6RpcCallFutureDrop(XL6RpcCallFuture* slot)
{
    /* An admitted constructor holds its view until the commit or rollback. */
    xrtFutureDestroy(xrtAtomicPtrLoad(&slot->Observer, XMEMORY_ACQUIRE));
    xrtFree(slot);
}

static bool destroyFuture(void* raw)
{
    xl6RpcCallFutureDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcCallFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.call.future", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyFuture, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

bool xl6RpcCallFutureReserve(XL6RpcCallFuture* slot)
{
    void* empty = NULL;
    if (!xrtAtomicPtrCompareExchange(&slot->Observer, &empty, slot, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    return true;
}

void xl6RpcCallFuturePublish(XL6RpcCallFuture* slot, bool batch, xfuture* observer)
{
    slot->Batch = batch;
    xrtAtomicPtrStore(&slot->Observer, observer, XMEMORY_RELEASE);
}

void xl6RpcCallFutureRollback(XL6RpcCallFuture* slot)
{
    xrtAtomicPtrStore(&slot->Observer, NULL, XMEMORY_RELEASE);
}

static int create(const XL6RpcCallConfig* source, bool batch, size_t count, XL6RpcCallFuture* slot,
                  XL6RpcWakeSignal* signal, xrpccall** output)
{
    *output = NULL;
    if (!xl6RpcCallFutureReserve(slot)) return -1;
    xrpccallconfig config = {0};
    if (source) {
        config.Size = source->Size;
        config.Timeout = source->Timeout;
    } else if (signal && !xrpcCallConfigInit(&config)) goto rollback;
    if (signal) {
        if (!xl6RpcWakeSignalRetain(signal)) goto rollback;
        config.Wake = xl6RpcWakeSignalSet;
        config.Drop = dropSignal;
        config.User = signal;
    }
    const xrpccallconfig* options = source || signal ? &config : NULL;
    xfuture* observer = NULL;
    if (!(batch ? xrpcBatchCallCreate(options, count, output, &observer)
                : xrpcCallCreate(options, output, &observer))) {
        if (signal) dropSignal(signal);
        goto rollback;
    }
    xl6RpcCallFuturePublish(slot, batch, observer);
    return 0;
rollback:
    xl6RpcCallFutureRollback(slot);
    return -1;
}

int xl6RpcCallCreate(const XL6RpcCallConfig* config, XL6RpcCallFuture* slot, XL6RpcWakeSignal* signal,
                     xrpccall** output)
{
    return create(config, false, 0, slot, signal, output);
}

int xl6RpcBatchCallCreate(const XL6RpcCallConfig* config, size_t count, XL6RpcCallFuture* slot,
                          XL6RpcWakeSignal* signal, xrpccall** output)
{
    return create(config, true, count, slot, signal, output);
}

static xfuture* observer(XL6RpcCallFuture* slot)
{
    void* raw = xrtAtomicPtrLoad(&slot->Observer, XMEMORY_ACQUIRE);
    if (raw && raw != slot) return raw;
    xrtSetErrorKind(XERR_STATE);
    return NULL;
}

int xl6RpcCallFutureState(XL6RpcCallFuture* slot)
{
    xfuture* future = observer(slot);
    return future ? (int)xrtFutureState(future) : -1;
}

int xl6RpcCallFutureDone(XL6RpcCallFuture* slot, bool* output)
{
    xfuture* future = observer(slot);
    if (!future) return 0;
    *output = xrtFutureDone(future);
    return 1;
}

int xl6RpcCallFutureCancel(XL6RpcCallFuture* slot, bool* output)
{
    xfuture* future = observer(slot);
    if (!future) return 0;
    *output = xrtFutureCancel(future);
    return 1;
}

int xl6RpcCallFutureWaitFor(XL6RpcCallFuture* slot, int64 timeout)
{
    xfuture* future = observer(slot);
    return future ? xrtFutureWaitFor(future, timeout) : XWAIT_ERROR;
}

static const xrpccallresult* result(XL6RpcCallFuture* slot)
{
    xfuture* future = observer(slot);
    return future ? xrtFutureValue(future) : NULL;
}

int xl6RpcCallFutureResult(XL6RpcCallFuture* slot, XL6RpcCallResult* output)
{
    const xrpccallresult* r = result(slot);
    if (!r) return 0;
    *output = (XL6RpcCallResult){r->Status, r->Delivery, r->Index,
        slot->Batch ? ((const xrpcbatchcallresult*)r)->Count : 0,
        r->Responses != NULL, r->Cause != NULL};
    return 1;
}

int xl6RpcCallFutureIndex(XL6RpcCallFuture* slot, size_t item, size_t* output)
{
    const xrpccallresult* r = result(slot);
    if (!r) return 0;
    if (!slot->Batch || item >= ((const xrpcbatchcallresult*)r)->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = ((const xrpcbatchcallresult*)r)->Indices[item];
    return 1;
}

int xl6RpcCallFutureResponses(XL6RpcCallFuture* slot, xrpcresponses** output)
{
    *output = NULL;
    const xrpccallresult* r = result(slot);
    if (!r) return -1;
    return r->Responses ? xl6RpcResponsesRetain(r->Responses, output) : 0;
}

bool xl6RpcCallFutureRaiseCause(XL6RpcCallFuture* slot)
{
    const xrpccallresult* r = result(slot);
    if (!r) return false;
    if (!r->Cause) return true;
    xrtSetError(r->Cause);
    return false;
}
