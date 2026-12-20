#include "xl6_foreign_resource.h"
#include "xl6_execution_tcp_internal.h"
#include "xl6_execution_tls_internal.h"
#include "xl6_net_buffer_internal.h"
#include "xl6_callback_failure.h"

typedef struct StreamHandoff {
    XL6_ForeignTcpConsumerV1 tcp;
    XL6_ForeignTlsConsumerV1 tls;
    void* data;
    xatomicptr* slot;
    void* stream;
    XL6_NetBufferV1* pending;
    bool accepted;
    xevent done;
    xatomic32 returned;
    xerror* error;
} StreamHandoff;

static void consume(StreamHandoff* transfer)
{
    XL6_NetBufferGuardV1 guard = {0};
    if (!xl6NetBufferEnterV1(transfer->pending, &guard)) return;
    if (transfer->pending->faulted) {
        xrtSetErrorKind(XERR_STATE);
    } else {
        xnetbuf* initial = &transfer->pending->native;
        transfer->accepted = transfer->tls
            ? transfer->tls(transfer->stream, initial, transfer->data)
            : transfer->tcp(transfer->stream, initial, transfer->data);
        /* Publish the move before the Worker delivers any further events.
         * Resource control excludes readers of the original stream slot. */
        if (transfer->accepted) xrtAtomicPtrStore(transfer->slot, NULL, XMEMORY_RELEASE);
    }
    xl6NetBufferLeaveV1(&guard);
}

static void posted(xnetworker* worker, void* data)
{
    (void)worker;
    StreamHandoff* transfer = data;
    xerror* previous = xrtTakeError();
    consume(transfer);
    transfer->error = xrtTakeError();
    (void)xrtEventSet(&transfer->done);
    xrtSetErrorTake(previous);
    xrtAtomic32Store(&transfer->returned, 1, XMEMORY_RELEASE);
}

static void dispatch(StreamHandoff* transfer)
{
    void* stream = xrtAtomicPtrLoad(transfer->slot, XMEMORY_ACQUIRE);
    xnetstream* transport = transfer->tls && stream ? xrtTlsStreamTransport(stream) : stream;
    xnetworker* worker = transport ? xrtNetStreamWorker(transport) : NULL;
    if (!worker) {
        xrtSetErrorKind(XERR_STATE);
        return;
    }
    transfer->stream = stream;
    if (xrtNetWorkerIsCurrent(worker)) {
        consume(transfer);
        return;
    }
    xnetengine* engine = xrtNetWorkerEngine(worker);
    if (xrtNetEngineCurrent(engine)) {
        xrtSetErrorKind(XERR_STATE);
        return;
    }
    if (!xrtEventInit(&transfer->done, true, false)) return;
    xrtAtomic32Init(&transfer->returned, 0);
    if (xrtNetEnginePost(engine, xrtNetWorkerIndex(worker), posted, transfer)) {
        /* Wakeup alone cannot end the stack loan. Even a failed event
         * notification must leave the transfer's committed state intact. */
        while (!xrtAtomic32Load(&transfer->returned, XMEMORY_ACQUIRE))
            (void)xrtEventWaitFor(&transfer->done, 50);
    } else transfer->error = xrtTakeError();
    (void)xrtEventUnit(&transfer->done);
    if (transfer->error) xrtSetErrorTake(transfer->error);
}

static bool handoff(xvalue* stream, xvalue* buffer, StreamHandoff* transfer)
{
    if (!transfer->tcp && !transfer->tls) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    XL6_NativeHandleAccessV1 source = {0}, initial = {0};
    const XL6_NativeHandlePolicyV1* policy = transfer->tls
        ? xl6TlsStreamHandlePolicyV1Get() : xl6TcpStreamHandlePolicyV1Get();
    if (!xl6NativeHandleAccessBeginV1(stream, policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &source))
        return false;
    bool pinned = xl6NativeHandleAccessBeginV1(buffer, xl6NetBufferHandlePolicyV1Get(),
        XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &initial);
    XL6_ExecutionScopeV1 scope = {0};
    bool controlled = pinned && xl6ExecutionResourceControlV1(source.raw, true, &scope);
    if (controlled) {
        transfer->pending = initial.raw;
        transfer->slot = transfer->tls ? &((XL6_TlsStreamResourceV1*)source.raw)->native
                                      : &((XL6_TcpStreamResourceV1*)source.raw)->native;
        dispatch(transfer);
    }
    xl6_error_scope cleanup = {0};
    if (!xl6ErrorScopeBeginCleanup(&cleanup, !transfer->accepted)) abort();
    if (controlled) xl6ExecutionResourceLeaveV1(&scope);
    if (pinned && !xl6NativeHandleAccessEndV1(&initial)) xl6ErrorScopeCaptureFailure(&cleanup);
    if (!xl6NativeHandleAccessEndV1(&source)) xl6ErrorScopeCaptureFailure(&cleanup);
    xl6_error_result result = xl6ErrorScopeEnd(&cleanup);
    if (!result.ok) {
        if (transfer->accepted) xl6CallbackFailureRecordV1(result);
        else xl6ErrorScopePropagateFailure(result);
    }
    return transfer->accepted;
}

bool xl6ForeignTcpHandoffV1(xvalue* stream, xvalue* buffer, XL6_ForeignTcpConsumerV1 accept, void* data)
{
    StreamHandoff transfer = {.tcp = accept, .data = data};
    return handoff(stream, buffer, &transfer);
}

bool xl6ForeignTlsHandoffV1(xvalue* stream, xvalue* buffer, XL6_ForeignTlsConsumerV1 accept, void* data)
{
    StreamHandoff transfer = {.tls = accept, .data = data};
    return handoff(stream, buffer, &transfer);
}
