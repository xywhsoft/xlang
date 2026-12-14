#include "connect_reference.h"
#include <stdlib.h>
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

typedef struct Factory {
    const xnetaddr* Address;
    xredisclientconfig Config;
    xredisclientinitconfig Setup;
} Factory;

static bool connectOne(xnetengine* engine, size_t slot, uint64 attempt, int64 timeout,
    ptr data, xredisclient** output)
{
    (void)slot;
    (void)attempt;
    Factory* factory = data;
    xredisclientinitconfig init = factory->Setup;
    init.Timeout = timeout;
    return xredisClientConnectInit(engine, factory->Address, 0, &factory->Config, &init, output);
}

static bool borrowOnce(xredispool* pool, bool discard)
{
    xfuture* acquired = NULL;
    if (xredisPoolAcquire(pool, 5000, &acquired) != XREDIS_ADMISSION_ACCEPTED) return false;
    const xredisleaseresult* result = resolved(acquired);
    xredislease* lease = NULL;
    if (result && result->Status == XREDIS_REQUEST_OK && xredisLeaseRetain(result->Lease))
        lease = result->Lease;
    xrtFutureDestroy(acquired);
    if (!lease) return false;
    xfuture* closed = xredisLeaseClosed(lease);
    bool ok = discard ? xredisLeaseAbort(lease) : xredisLeaseReturn(lease);
    xredisLeaseRelease(lease);
    const xredisleaseclosedresult* end = closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK
        ? resolved(closed) : NULL;
    ok = ok && end && end->Reusable != discard;
    xrtFutureDestroy(closed);
    return ok;
}

static bool maintain(xnetengine* engine, const xnetaddr* remote, size_t count)
{
    Factory factory = {.Address = remote};
    xredispoolconnectconfig options;
    if (!xredisClientConfigInit(&factory.Config) || !xredisClientInitConfigInit(&factory.Setup) ||
            !xredisPoolConnectConfigInit(&options)) return false;
    factory.Setup.Mode = XREDIS_INIT_RESP2;
    options.Protocol = XREDIS_RESP2;
    options.RetryMin = options.RetryMax = 1;
    options.Connect = connectOne;
    options.Data = &factory;
    xredispool* pool = NULL;
    if (xredisPoolConnect(engine, 0, 1, NULL, &options, &pool) != XREDIS_ADMISSION_ACCEPTED) return false;
    bool ok = true;
    for (size_t i = 0; ok && i < count; ++i) ok = borrowOnce(pool, i + 1 < count);
    xredispoolconnectinfo info = {.Size = sizeof(info)};
    ok = ok && xredisPoolConnectInfo(pool, &info) && info.Attempts == count && info.Connected == count;
    xfuture* closed = xredisPoolClosed(pool);
    bool closing = xredisPoolClose(pool);
    /* Keep the stack context alive until the worker has retired. */
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    ok = closing && ok;
    xrtFutureDestroy(closed);
    xredisPoolRelease(pool);
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, bool refill, RedisSample* output)
{
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; ok && i < (refill ? 1 : count); ++i)
        ok = maintain(engine, remote, refill ? count : 1);
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleConnect(xvalue* engine, xvalue* address, size_t count, bool refill, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, refill, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
