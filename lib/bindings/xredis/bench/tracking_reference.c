#include "tracking_reference.h"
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

static bool invalidation(const xredisreply* reply)
{
    xredistrackingevent event;
    xredisreplyvalue key;
    return xredisTrackingEventRead(reply, &event) == XREDIS_TRACKING_EVENT &&
        event.Kind == XREDIS_TRACKING_KEYS && event.Keys == 1 &&
        xredisReplyGet(reply, event.FirstKey, &key) &&
        key.Data.Size == 3 && !memcmp(key.Data.Data, "a\0b", 3);
}

static bool replica(const xredisreply* reply)
{
    xredisroleinfo info;
    xredisrolereplica entry;
    return xredisRoleRead(reply, NULL, &info) == XREDIS_ROLE_VALUE &&
        xredisRoleReplicaNext(&info.Replicas, &entry) && entry.Port == 6380 && entry.Offset == 2 &&
        entry.Host.Size == 3 && !memcmp(entry.Host.Data, "h\0x", 3);
}

int xredisSampleInspect(const xredisreply* reply, size_t count, bool role, RedisSample* output)
{
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    if (role) {
        for (size_t i = 0; ok && i < count; ++i) ok = replica(reply);
    } else {
        for (size_t i = 0; ok && i < count; ++i) ok = invalidation(reply);
    }
    finish(before, start, output);
    return ok;
}

static bool query(xredisclient* client, const xbytesview* args, bool caching, uint64 sequence)
{
    xfuture* pending = NULL;
    xredisadmission admission = caching
        ? xredisClientCachingCall(client, true, args, 2, 5000, &pending)
        : xredisClientTrackingCall(client, args, 2, 5000, &pending);
    if (admission != XREDIS_ADMISSION_ACCEPTED) return false;
    xfutureresult value;
    bool ok = xrtFutureResult(pending, &value) && value.State == XFUTURE_RESOLVED;
    const xredistrackingresult* result = ok ? value.Value : NULL;
    ok = result && result->Request.Status == XREDIS_REQUEST_OK && result->Sequence == sequence;
    if (ok && caching) {
        const xrediscachingresult* pair = value.Value;
        ok = pair->ControlReceived && pair->Control.Request.Status == XREDIS_REQUEST_OK &&
            pair->Control.Sequence == sequence - 2;
    }
    xredistrackingpush push = {0};
    ok = ok && xredisClientTrackingTake(client, &push) && push.Sequence == sequence - 1 &&
        invalidation(push.Reply);
    xredisReplyRelease(push.Reply);
    xrtFutureDestroy(pending);
    return ok;
}

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, bool caching, RedisSample* output)
{
    const xbytesview args[] = {XRT_BYTES_LITERAL("GET"), XRT_BYTES_LITERAL("a\0b")};
    xredisclientinitconfig init;
    xredisclient* client = NULL;
    if (!xredisClientInitConfigInit(&init) ||
            !xredisClientConnectInit(engine, remote, 0, NULL, &init, &client)) return false;
    xfuture* ready = xredisClientReady(client);
    bool ok = ready && xrtFutureWaitFor(ready, 5000) == XWAIT_OK &&
        xredisClientTrackingObserve(client, 0) == XREDIS_ADMISSION_ACCEPTED;
    xrtFutureDestroy(ready);
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i)
        ok = query(client, args, caching, (i + 1) * (caching ? 3 : 2));
    finish(before, start, output);
    xfuture* closed = xredisClientClosed(client);
    bool closing = xredisClientClose(client);
    xredisClientRelease(client);
    ok = closing && closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK && ok;
    xrtFutureDestroy(closed);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleTracking(xvalue* engine, xvalue* address, size_t count, bool caching, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, caching, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
