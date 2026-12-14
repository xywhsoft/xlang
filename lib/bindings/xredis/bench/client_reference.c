#include "client_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <string.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static bool ping(xredisclient* client, const xbytesview* command)
{
    xfuture* request = NULL;
    if (xredisClientCall(client, command, 1, 5000, &request) != XREDIS_ADMISSION_ACCEPTED) return false;
    xfutureresult value;
    const xredisrequestresult* result = xrtFutureResult(request, &value) && value.State == XFUTURE_RESOLVED
        ? value.Value : NULL;
    xredisreplyvalue node;
    bool ok = result && result->Status == XREDIS_REQUEST_OK && result->Delivery == XREDIS_REPLIED &&
        result->Reply && xredisReplyGet(result->Reply, 0, &node) && node.Type == XREDIS_REPLY_SIMPLE_STRING &&
        node.Data.Size == 4 && memcmp(node.Data.Data, "PONG", 4) == 0;
    xrtFutureDestroy(request);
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

static bool sample(xnetengine* engine, const xnetaddr* remote, size_t count, bool info, RedisSample* output)
{
    const xbytesview command = XRT_BYTES_LITERAL("PING");
    xredisclient* client = NULL;
    if (info) {
        if (!xredisClientConnect(engine, remote, 0, NULL, &client)) return false;
        if (!shutdownClient(client)) { xredisClientRelease(client); return false; }
    }
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    if (info) {
        for (size_t i = 0; i < count && ok; ++i) {
            xredisclientinfo state = {.Size = sizeof(state)};
            ok = xredisClientInfo(client, &state) && state.State == XREDIS_CLIENT_CLOSED && state.Requests == 0;
        }
    } else {
        if (!xredisClientConnect(engine, remote, 0, NULL, &client)) return false;
        for (size_t i = 0; i < count && ok; ++i) ok = ping(client, &command);
        ok = shutdownClient(client) && ok;
        xredisClientRelease(client);
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    if (info) xredisClientRelease(client);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleClient(xvalue* engine, xvalue* address, size_t count, bool info, RedisSample* output)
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
            ok = sample(scope.engine, a.raw, count, info, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
