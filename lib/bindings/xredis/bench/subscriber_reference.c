#include "subscriber_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <string.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static bool deliver(xredisclient* client, const xbytesview* name)
{
    xfuture *signal = NULL, *request = NULL;
    xfutureresult value;
    xredisreply* reply = NULL;
    size_t taken = 0;
    xredispubsubevent event;
    bool ok = xredisSubscriberReadable(client, &signal) == XREDIS_ADMISSION_ACCEPTED &&
        xredisSubscriberCommand(client, XREDIS_PUBSUB_CMD_SUBSCRIBE, name, 1, 5000, &request) == XREDIS_ADMISSION_ACCEPTED &&
        xrtFutureResult(request, &value) && value.State == XFUTURE_RESOLVED;
    const xredissubscriberresult* result = ok ? value.Value : NULL;
    ok = result && result->Request.Status == XREDIS_REQUEST_OK && result->Acknowledged == 1 &&
        result->Subscriptions == 1 && xrtFutureWaitFor(signal, 5000) == XWAIT_OK &&
        xredisSubscriberTakeBatch(client, &reply, 1, &taken) && taken == 1 &&
        xredisPubSubEventRead(reply, &event) == XREDIS_PUBSUB_EVENT && event.Kind == XREDIS_PUBSUB_MESSAGE &&
        event.Channel.Size == 1 && event.Channel.Data[0] == 'n' && !event.Pattern.Data &&
        event.Payload.Size == 3 && !memcmp(event.Payload.Data, "A\0B", 3);
    xredisReplyRelease(reply);
    xrtFutureDestroy(signal);
    xrtFutureDestroy(request);
    return ok;
}

static bool startSubscriber(xnetengine* engine, const xnetaddr* remote, xredisclient** client)
{
    if (!xredisClientConnect(engine, remote, 0, NULL, client)) return false;
    xfuture* ready = xredisClientReady(*client);
    bool ok = ready && xrtFutureWaitFor(ready, 5000) == XWAIT_OK &&
        xredisSubscriberStart(*client, NULL) == XREDIS_ADMISSION_ACCEPTED;
    xrtFutureDestroy(ready);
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

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, bool info, bool closed, RedisSample* output)
{
    const xbytesview name = XRT_BYTES_LITERAL("n");
    xredisclient* client = NULL;
    if (info && !startSubscriber(engine, remote, &client)) {
        if (client) { shutdownClient(client); xredisClientRelease(client); }
        return false;
    }
    if (closed && !shutdownClient(client)) {
        xredisClientRelease(client);
        return false;
    }
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    if (info) {
        for (size_t i = 0; i < count && ok; ++i) {
            xredissubscriberinfo state = {.Size = sizeof(state)};
            ok = xredisSubscriberInfo(client, &state) && state.Entries == 0 && state.Messages == 0;
        }
    } else {
        ok = startSubscriber(engine, remote, &client);
        for (size_t i = 0; i < count && ok; ++i) ok = deliver(client, &name);
        if (client) {
            ok = shutdownClient(client) && ok;
            xredisClientRelease(client);
        }
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    if (info) {
        if (!closed) ok = shutdownClient(client) && ok;
        xredisClientRelease(client);
    }
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleSubscriber(xvalue* engine, xvalue* address, size_t count, bool info, bool closed, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, info, closed, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
