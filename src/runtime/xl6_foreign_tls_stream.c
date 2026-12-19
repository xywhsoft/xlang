#include "xl6_foreign_resource.h"
#include "xl6_native_handle.h"
#include "xl6_execution_tls_internal.h"
#include "src/api/xl_foreign_error.h"
#include <stdlib.h>

/* Session metadata and TLS writes are only available on the stream's
 * network worker. Never run a language callback on that worker. */
typedef struct TlsVisit {
    xtlsstream* stream;
    XL6_ForeignTlsStreamVisitV1 visit;
    void* data;
    xevent ready;
    xatomic32 done;
    xerror* error;
    bool ok;
} TlsVisit;

static void runVisit(xnetworker* worker, void* data)
{
    (void)worker;
    TlsVisit* call = data;
    xerror* previous = xrtTakeError();
    call->ok = call->visit(call->stream, call->data);
    call->error = xrtTakeError();
    if (!xrtEventSet(&call->ready)) {
        if (!call->error) call->error = xrtTakeError();
        call->ok = false;
    }
    xrtSetErrorTake(previous);
    /* The waiting caller can destroy the event only after Set returns. */
    xrtAtomic32Store(&call->done, 1, XMEMORY_RELEASE);
}

static bool dispatch(XL6_TlsScopeV1* scope, XL6_ForeignTlsStreamVisitV1 visit, void* data)
{
    xnetstream* transport = xrtTlsStreamTransport(scope->stream);
    xnetworker* worker = transport ? xrtNetStreamWorker(transport) : NULL;
    if (!worker) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    xnetengine* engine = xrtNetWorkerEngine(worker);
    xnetworker* current = xrtNetEngineCurrent(engine);
    if (current == worker) return visit(scope->stream, data);
    if (current) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }

    TlsVisit call = {.stream = scope->stream, .visit = visit, .data = data};
    if (!xrtEventInit(&call.ready, false, false)) return false;
    bool posted = xrtNetEnginePost(engine, xrtNetWorkerIndex(worker), runVisit, &call);
    xerror* error = posted ? NULL : xrtTakeError();
    if (posted) {
        /* An accepted post runs exactly once. Even on wait failure the
         * stack frame, visitor code and borrowed output must stay alive. */
        while (!xrtAtomic32Load(&call.done, XMEMORY_ACQUIRE)) {
            /* A failed event notification must not strand the caller. */
            xwaitresult result = xrtEventWaitFor(&call.ready, 1000);
            if (result == XWAIT_TIMEOUT) continue;
            if (result != XWAIT_OK) error = xrtTakeError();
            while (!xrtAtomic32Load(&call.done, XMEMORY_ACQUIRE)) xrtThreadYield();
            break;
        }
        if (call.error) {
            xrtErrorFree(error);
            error = call.error;
        }
    }
    bool closed = xrtEventUnit(&call.ready);
    if (error) xrtSetErrorTake(error);
    return posted && call.ok && !error && closed;
}

bool xl6ForeignTlsStreamVisitV1(xvalue* owner, XL6_ForeignTlsStreamVisitV1 visit, void* data)
{
    if (!visit) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(owner, xl6TlsStreamHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;

    /* Refuse closing resources. The execution scope also keeps the stream
     * alive if another thread requests retirement during the call. */
    XL6_TlsScopeV1 scope = {0};
    bool entered = xl6ExecutionTlsStreamEnterV1(access.raw, true, &scope);
    bool ok = entered && dispatch(&scope, visit, data);

    xl6_error_scope cleanup = {0};
    if (!xl6ErrorScopeBeginCleanup(&cleanup, !ok)) abort();
    if (entered) xl6ExecutionTlsLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) xl6ErrorScopeCaptureFailure(&cleanup);
    xl6_error_result result = xl6ErrorScopeEnd(&cleanup);
    if (!result.ok) xl6ErrorScopePropagateFailure(result);
    return ok && result.ok;
}
