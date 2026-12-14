#include "transaction_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static bool shutdownClient(xredisclient* client)
{
    bool ok = xredisClientClose(client);
    xfuture* closed = xredisClientClosed(client);
    ok = ok && closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK;
    xrtFutureDestroy(closed);
    return ok;
}

static const void* resolved(xfuture* future)
{
    xfutureresult result;
    return future && xrtFutureResult(future, &result) && result.State == XFUTURE_RESOLVED ? result.Value : NULL;
}

static bool execute(xredisclient* client, const xredistransactioncommand* commands, size_t width, bool watched)
{
    xrediswatch* watch = NULL;
    xfuture* tx = NULL;
    if (watched) {
        xfuture* start = NULL;
        const xbytesview key = XRT_BYTES_LITERAL("key");
        if (xredisClientWatch(client, &key, 1, NULL, &start) != XREDIS_ADMISSION_ACCEPTED) return false;
        const xrediswatchresult* result = resolved(start);
        if (result && result->Request.Status == XREDIS_REQUEST_OK && xredisWatchRetain(result->Watch))
            watch = result->Watch;
        xrtFutureDestroy(start);
        if (!watch) return false;
    }
    xredisadmission admission = watched ? xredisWatchCommit(watch, commands, width, 5000, &tx)
                                        : xredisClientTransaction(client, commands, width, NULL, 5000, &tx);
    const xredistransactionresult* result = admission == XREDIS_ADMISSION_ACCEPTED ? resolved(tx) : NULL;
    bool ok = result && result->Request.Status == XREDIS_REQUEST_OK && result->Request.Reply &&
        result->Execution == XREDIS_TRANSACTION_EXECUTED && result->Queued == width;
    xrtFutureDestroy(tx);
    if (watch) {
        xfuture* closed = xredisWatchClosed(watch);
        const xrediswatchclosedresult* end = closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK
            ? resolved(closed) : NULL;
        ok = ok && end && end->Reason == XREDIS_REQUEST_OK && end->Reusable;
        xrtFutureDestroy(closed);
        xredisWatchRelease(watch);
    }
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, size_t width,
                   bool watched, RedisSample* output)
{
    const xbytesview ping = XRT_BYTES_LITERAL("PING");
    xredistransactioncommand commands[9];
    if (!width || width > 9) return false;
    for (size_t i = 0; i < width; ++i) commands[i] = (xredistransactioncommand){&ping, 1};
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
    for (size_t i = 0; i < count && ok; ++i) ok = execute(client, commands, width, watched);
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    ok = shutdownClient(client) && ok;
    xredisClientRelease(client);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleTransaction(xvalue* engine, xvalue* address, size_t count, size_t width, bool watched, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, width, watched, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
