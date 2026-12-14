#include "session_reference.h"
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
    xevent* Ready;
    const xnetaddr* Address;
    xredisclientconfig Config;
    xredisclientinitconfig Setup;
} Factory;

static bool connectOne(xnetengine* engine, uint64 attempt, int64 timeout,
    ptr data, xredisclient** output)
{
    (void)attempt;
    Factory* factory = data;
    xredisclientinitconfig init = factory->Setup;
    init.Timeout = timeout;
    return xredisClientConnectInit(engine, factory->Address, 0, &factory->Config, &init, output);
}

static void notify(xredissubscriptionsession* session, const xredissubscriptionsessioninfo* info, ptr data)
{
    (void)session;
    if (info->State == XREDIS_SESSION_ONLINE) xrtEventSet(((Factory*)data)->Ready);
}

static void finish(RedisSample before, double start, RedisSample* output)
{
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
}

static bool follow(xnetengine* engine, const xnetaddr* address, xredissubscriptions* store,
    size_t count, bool reading, RedisSample* output)
{
    Factory factory = {.Address = address};
    xredissubscriptionsessionconfig options;
    if (!xredisClientConfigInit(&factory.Config) || !xredisClientInitConfigInit(&factory.Setup) ||
            !xredisSubscriptionSessionConfigInit(&options)) return false;
    factory.Setup.Mode = XREDIS_INIT_RESP2;
    factory.Ready = xrtEventCreate(false, false);
    if (!factory.Ready) return false;
    options.Protocol = XREDIS_RESP2;
    options.Connect = connectOne;
    options.Notify = notify;
    options.Data = &factory;
    xredissubscriptionsession* session = NULL;
    if (xredisSubscriptionSessionCreate(engine, 0, store, &options, &session) != XREDIS_ADMISSION_ACCEPTED) {
        xrtEventDestroy(factory.Ready);
        return false;
    }
    bool ok = xrtEventWaitFor(factory.Ready, 5000) == XWAIT_OK;
    xredissubscriptionsessioncurrent current = {0};
    RedisSample before = {0};
    double start = 0;
    if (reading) {
        xredisSampleHeap(&before);
        start = xrtTimer();
    }
    for (size_t i = 0; ok && i < count; ++i) {
        xredissubscriberinfo info = {.Size = sizeof(info)};
        ok = xredisSubscriptionSessionCurrent(session, &current) == XREDIS_ADMISSION_ACCEPTED &&
            current.Generation == 1 && current.Revision == 1 &&
            xredisSubscriberInfo(current.Client, &info) && info.Subscriptions == 1;
        if (current.Client) xredisClientRelease(current.Client);
        current = (xredissubscriptionsessioncurrent){0};
    }
    if (reading) finish(before, start, output);
    xfuture* closed = xredisSubscriptionSessionClosed(session);
    bool closing = xredisSubscriptionSessionClose(session);
    xredisSubscriptionSessionRelease(session);
    /* Do not leave the stack context while the controller can still notify. */
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    const xredissubscriptionsessionclosed* result = resolved(closed);
    ok = ok && closing && result && result->Status == XREDIS_REQUEST_OK &&
        result->Attempts == 1 && result->Generations == 1;
    xrtFutureDestroy(closed);
    xrtEventDestroy(factory.Ready);
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* address, size_t count, bool reading, RedisSample* output)
{
    const xbytesview name = XRT_BYTES_LITERAL("a\0b");
    xredissubscriptions* store = NULL;
    uint64 revision;
    bool ok = xredisSubscriptionsCreate(NULL, &store) &&
        xredisSubscriptionsApply(store, XREDIS_PUBSUB_CMD_SUBSCRIBE, &name, 1, &revision) ==
            XREDIS_ADMISSION_ACCEPTED && revision == 1;
    if (reading) ok = ok && follow(engine, address, store, count, true, output);
    else {
        RedisSample before;
        xredisSampleHeap(&before);
        double start = xrtTimer();
        for (size_t i = 0; ok && i < count; ++i) ok = follow(engine, address, store, 1, false, output);
        finish(before, start, output);
    }
    xredisSubscriptionsRelease(store);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleSession(xvalue* engine, xvalue* address, size_t count, bool reading, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, reading, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
