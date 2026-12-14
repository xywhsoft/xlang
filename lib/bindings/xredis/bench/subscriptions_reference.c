#include "subscriptions_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <string.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static void finish(RedisSample before, double start, RedisSample* output)
{
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
}

static bool addName(xredissubscriptions* store, const xbytesview* name)
{
    uint64 revision;
    return xredisSubscriptionsApply(store, XREDIS_PUBSUB_CMD_SUBSCRIBE, name, 1, &revision) ==
        XREDIS_ADMISSION_ACCEPTED && revision == 1;
}

int xredisSampleSubscriptions(size_t count, bool snapshot, RedisSample* output)
{
    const xbytesview name = XRT_BYTES_LITERAL("a\0b");
    xredissubscriptions* store = NULL;
    bool ok = !snapshot || (xredisSubscriptionsCreate(NULL, &store) && addName(store, &name));
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    if (snapshot) {
        for (size_t i = 0; i < count && ok; ++i) {
            xredissubscriptionsnapshot* view = NULL;
            xredissubscriptionview item;
            ok = xredisSubscriptionsSnapshot(store, &view) && xredisSubscriptionSnapshotAt(view, 0, &item) &&
                item.Family == XREDIS_PUBSUB_CMD_SUBSCRIBE && item.Name.Size == name.Size &&
                !memcmp(item.Name.Data, name.Data, name.Size);
            xredisSubscriptionSnapshotRelease(view);
        }
    } else {
        for (size_t i = 0; i < count && ok; ++i) {
            uint64 revision;
            ok = xredisSubscriptionsCreate(NULL, &store) && addName(store, &name) && addName(store, &name) &&
                xredisSubscriptionsApply(store, XREDIS_PUBSUB_CMD_UNSUBSCRIBE, &name, 1, &revision) ==
                    XREDIS_ADMISSION_ACCEPTED && revision == 2;
            xredisSubscriptionsRelease(store);
            store = NULL;
        }
    }
    finish(before, start, output);
    xredisSubscriptionsRelease(store);
    return ok;
}

static bool shutdownClient(xredisclient* client)
{
    bool ok = xredisClientClose(client);
    xfuture* closed = xredisClientClosed(client);
    ok = ok && closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK;
    xrtFutureDestroy(closed);
    return ok;
}

static bool restore(xnetengine* engine, const xnetaddr* remote, xredissubscriptions* store)
{
    xredisclient* client = NULL;
    if (!xredisClientConnect(engine, remote, 0, NULL, &client)) return false;
    xfuture* ready = xredisClientReady(client);
    bool ok = ready && xrtFutureWaitFor(ready, 5000) == XWAIT_OK;
    xrtFutureDestroy(ready);
    xredissubscriptionreplay* replay = NULL;
    ok = ok && xredisSubscriptionReplayCreate(store, client, NULL, &replay) == XREDIS_ADMISSION_ACCEPTED &&
        xredisSubscriptionReplayStep(replay) == XREDIS_SUBSCRIPTIONS_WAIT;
    if (ok) {
        xfuture* pending = xredisSubscriptionReplayPending(replay);
        ok = !pending || xrtFutureWaitFor(pending, 5000) == XWAIT_OK;
        xrtFutureDestroy(pending);
        xredissubscriptionreplayresult result = {.Size = sizeof(result)};
        ok = ok && xredisSubscriptionReplayStep(replay) == XREDIS_SUBSCRIPTIONS_DONE &&
            xredisSubscriptionReplayResult(replay, &result) && result.Status == XREDIS_SUBSCRIPTIONS_OK &&
            result.Revision == 1 && result.Acknowledged == 1 && result.Batches == 1;
    }
    xredisSubscriptionReplayDestroy(replay);
    ok = shutdownClient(client) && ok;
    xredisClientRelease(client);
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, RedisSample* output)
{
    const xbytesview name = XRT_BYTES_LITERAL("a\0b");
    xredissubscriptions* store = NULL;
    bool ok = xredisSubscriptionsCreate(NULL, &store) && addName(store, &name);
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) ok = restore(engine, remote, store);
    finish(before, start, output);
    xredisSubscriptionsRelease(store);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleReplay(xvalue* engine, xvalue* address, size_t count, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
