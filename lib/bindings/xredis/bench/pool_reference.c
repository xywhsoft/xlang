#include "pool_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static const void* resolved(xfuture* future)
{
    xfutureresult result;
    return future && xrtFutureResult(future, &result) && result.State == XFUTURE_RESOLVED ? result.Value : NULL;
}

static bool execute(xredispool* pool, bool shared, bool ping)
{
    xredislease* lease = NULL;
    if (!shared) {
        xfuture* acquire = NULL;
        if (xredisPoolAcquire(pool, 5000, &acquire) != XREDIS_ADMISSION_ACCEPTED) return false;
        const xredisleaseresult* result = resolved(acquire);
        if (result && result->Status == XREDIS_REQUEST_OK && xredisLeaseRetain(result->Lease))
            lease = result->Lease;
        xrtFutureDestroy(acquire);
        if (!lease) return false;
    }
    bool ok = true;
    if (ping) {
        const xbytesview command = XRT_BYTES_LITERAL("PING");
        xfuture* request = NULL;
        xredisadmission status = shared ? xredisSharedPoolCall(pool, &command, 1, 5000, &request)
                                        : xredisLeaseCall(lease, &command, 1, 5000, &request);
        const xredisrequestresult* result = status == XREDIS_ADMISSION_ACCEPTED ? resolved(request) : NULL;
        ok = result && result->Status == XREDIS_REQUEST_OK && result->Delivery == XREDIS_REPLIED && result->Reply;
        xrtFutureDestroy(request);
    }
    if (lease) {
        xfuture* closed = xredisLeaseClosed(lease);
        bool returned = xredisLeaseReturn(lease);
        xredisLeaseRelease(lease);
        const xredisleaseclosedresult* end = closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK
            ? resolved(closed) : NULL;
        ok = ok && returned && end && end->Reason == XREDIS_REQUEST_OK && end->Reusable;
        xrtFutureDestroy(closed);
    }
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, bool shared, bool ping, RedisSample* output)
{
    xredisclientinitconfig init;
    if (!xredisClientInitConfigInit(&init)) return false;
    init.Mode = XREDIS_INIT_RESP2;
    xredisclient* client = NULL;
    if (!xredisClientConnectInit(engine, remote, 0, NULL, &init, &client)) return false;
    xfuture* ready = xredisClientReady(client);
    const xredisreadyresult* state = ready && xrtFutureWaitFor(ready, 5000) == XWAIT_OK ? resolved(ready) : NULL;
    bool ok = state && state->Status == XREDIS_READY_OK;
    xrtFutureDestroy(ready);
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    xredispool* pool = NULL;
    xredisadmission status = shared ? xredisSharedPoolCreate(engine, 0, &client, 1, NULL, &pool)
                                    : xredisPoolCreate(engine, 0, &client, 1, NULL, &pool);
    if (status != XREDIS_ADMISSION_ACCEPTED) {
        xredisClientClose(client);
        xredisClientRelease(client);
        return false;
    }
    xredisClientRelease(client);
    for (size_t i = 0; i < count && ok; ++i) ok = execute(pool, shared, ping);
    xfuture* closed = xredisPoolClosed(pool);
    bool closing = xredisPoolClose(pool);
    ok = closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK && closing && ok;
    xrtFutureDestroy(closed);
    xredisPoolRelease(pool);
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSamplePool(xvalue* engine, xvalue* address, size_t count, bool shared, bool ping, RedisSample* output)
{
    XL6_NativeHandleAccessV1 e = {0}, a = {0};
    XL6_ExecutionScopeV1 scope = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, key), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return 0;
    bool ok = false;
    if (xl6NativeHandleAccessBeginV1(xrtValueObjectGet(address, key), xl6NetAddressHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &a)) {
        if (xl6ExecutionResourceEnterV1(e.raw, true, &scope)) {
            ok = sample(scope.engine, a.raw, count, shared, ping, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
