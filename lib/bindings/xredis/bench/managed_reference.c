#include "managed_reference.h"
#include <stdlib.h>
#include <string.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

/* The policy denies this fixture's seed before any network submission. */
static bool authorize(const xredisclusteraddress* address, ptr data)
{
    (void)data;
    return address->Host.Size == 1 && address->Host.Data[0] == 'h' &&
        address->Port == 6379 && !address->Tls && address->Slot != 0;
}

static bool connectNode(const xredisclusteraddress* endpoint, xnetengine* engine,
    size_t slot, uint64 attempt, int64 timeout, ptr data, xredisclient** client)
{
    (void)endpoint;
    (void)engine;
    (void)slot;
    (void)attempt;
    (void)timeout;
    (void)data;
    (void)client;
    abort();
}

static bool closeManaged(xredisclusterclient* client)
{
    xfuture* stopped = xredisClusterClientClosed(client);
    bool ok = xredisClusterClientClose(client);
    xredisClusterClientRelease(client);
    if (!stopped || xrtFutureWaitFor(stopped, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(stopped);
    return ok;
}

static bool sample(xnetengine* engine, size_t count, int scenario, RedisSample* output)
{
    xredisclusternodesconfig config;
    xredisclusterclientconfig settings;
    if (!xredisClusterNodesConfigInit(&config) || !xredisClusterClientConfigInit(&settings)) return false;
    settings.RefreshMin = settings.RefreshRetryMax = 60000;
    config.Authorize = authorize;
    config.Connect = connectNode;
    xredisclusternodes* nodes = NULL;
    if (xredisClusterNodesCreate(engine, 0, &config, &nodes) != XREDIS_ADMISSION_ACCEPTED) return false;
    xredisclusteraddress seed = {.Host = {(const uint8*)"h", 1}, .Port = 6379};
    xredisclusterclient* client = NULL;
    if (xredisClusterClientCreate(engine, 0, nodes, &seed, 1, &settings, &client) != XREDIS_ADMISSION_ACCEPTED) abort();
    const xbytesview ping = {(const uint8*)"PING", 4};
    xredisclusterclientinfo stats = {.Size = sizeof(stats)};
    for (int i = 0; i < 5000; ++i) {
        if (!xredisClusterClientInfo(client, &stats)) abort();
        if (stats.RefreshFailures) break;
        xrtSleep(1);
    }
    if (!xredisClusterClientInfo(client, &stats) || stats.RefreshFailures != 1) abort();
    bool ok = true;
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        if (scenario == 0) {
            xredisclusterclient* copy = NULL;
            ok = xredisClusterClientCreate(engine, 0, nodes, &seed, 1, &settings, &copy) == XREDIS_ADMISSION_ACCEPTED &&
                closeManaged(copy);
        } else if (scenario == 3) {
            xredisclusterclientinfo info = {.Size = sizeof(info)};
            ok = xredisClusterClientInfo(client, &info) && info.Generation == 0 && info.Dirty;
        } else {
            xfuture* future = NULL;
            if (scenario == 1) {
                ok = xredisClusterClientCall(client, 42, &ping, 1, 0, &future) == XREDIS_ADMISSION_ACCEPTED &&
                     xrtFutureWaitFor(future, 5000) == XWAIT_OK;
            } else {
                xredisclusterwait wait = {0};
                ok = xredisClusterClientCallSync(client, 42, &ping, 1, 0, &wait) == XREDIS_ADMISSION_ACCEPTED &&
                     wait.Wait == XWAIT_OK;
                future = wait.Future;
            }
            const xredisclusterclientresult* result = ok && xrtFutureState(future) == XFUTURE_RESOLVED ?
                xrtFutureValue(future) : NULL;
            ok = result && result->Status == XREDIS_CLUSTER_CLIENT_TIMEOUT && !result->RouteObserved;
            xrtFutureDestroy(future);
        }
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    if (scenario == 1 || scenario == 2)
        ok = ok && xredisClusterClientInfo(client, &stats) && stats.Completed == count;
    ok = ok && xredisClusterClientInfo(client, &stats) && stats.RefreshFailures == 1;
    if (!closeManaged(client)) abort();
    xfuture* closed = xredisClusterNodesClosed(nodes);
    if (!xredisClusterNodesClose(nodes)) abort();
    xredisClusterNodesRelease(nodes);
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(closed);
    return ok;
}

int xredisSampleManaged(xvalue* engine, size_t count, int scenario, RedisSample* output)
{
    XL6_NativeHandleAccessV1 e = {0};
    XL6_ExecutionScopeV1 scope = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, key), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return 0;
    bool ok = false;
    if (xl6ExecutionResourceEnterV1(e.raw, true, &scope)) {
        ok = sample(scope.engine, count, scenario, output);
        xl6ExecutionResourceLeaveV1(&scope);
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
