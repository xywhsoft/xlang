#include "nodes_reference.h"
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

typedef struct Factory {
    const xnetaddr* Address;
    xredisclientconfig Config;
    xredisclientinitconfig Setup;
} Factory;

static bool authorize(const xredisclusteraddress* endpoint, ptr data)
{
    (void)data;
    return endpoint->Host.Size == 1 && endpoint->Host.Data[0] == 'h' &&
        endpoint->Port == 6379 && !endpoint->Tls && endpoint->Slot != 15880;
}

static bool connectNode(const xredisclusteraddress* endpoint, xnetengine* engine,
    size_t slot, uint64 attempt, int64 timeout, ptr data, xredisclient** client)
{
    (void)endpoint;
    (void)slot;
    (void)attempt;
    Factory* factory = data;
    xredisclientinitconfig setup = factory->Setup;
    setup.Timeout = timeout;
    return xredisClientConnectInit(engine, factory->Address, 0, &factory->Config, &setup, client);
}

static bool closeCache(xredisclusternodes* cache)
{
    xfuture* closed = xredisClusterNodesClosed(cache);
    bool ok = xredisClusterNodesClose(cache);
    xredisClusterNodesRelease(cache);
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(closed);
    return ok;
}

static bool prime(xredisclusternodes* cache, const xredisclusteraddress* address)
{
    xredispool* pool = NULL;
    if (xredisClusterNodesGetPool(address, 5000, cache, &pool) != XREDIS_CLUSTER_POOL_READY) return false;
    xredispoolconnectinfo info = {.Size = sizeof(info)};
    for (size_t i = 0; i < 5000; ++i) {
        if (!xredisPoolConnectInfo(pool, &info) || info.Connected) break;
        xrtSleep(1);
    }
    xredisPoolRelease(pool);
    return info.Connected == 1;
}

static bool denyRoute(xredisclustertopology* topology, xredisclusterrouteconfig* config)
{
    const xbytesview args[] = {{(const uint8*)"GET", 3}, {(const uint8*)"profile:{user:42}", 17}};
    xbytesview source = {(const uint8*)"source", 6};
    xredisclusterroute* route = NULL;
    if (xredisClusterRouteCreate(topology, source, 15880, args, 2, config, &route) != XREDIS_ADMISSION_ACCEPTED)
        return false;
    xredisclusterrouteresult result = {.Size = sizeof(result)};
    bool ok = xredisClusterRouteStep(route) == XREDIS_CLUSTER_ROUTE_DONE &&
        xredisClusterRouteResult(route, &result) && result.Status == XREDIS_CLUSTER_ROUTE_POLICY &&
        result.Attempts == 0 && result.ProviderCalls == 1 && result.Address.Host.Size == 1 &&
        result.Address.Host.Data[0] == 'h' && !result.AttemptAddress.Host.Size;
    xredisClusterRouteDestroy(route);
    return ok;
}

static void finish(RedisSample before, double start, RedisSample* output)
{
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
}

static bool sample(xredisreply* reply, xnetengine* engine, const xnetaddr* address,
    size_t count, int scenario, RedisSample* output)
{
    Factory factory = {.Address = address};
    xredisclusternodesconfig config;
    xredisclusterrouteconfig routing;
    xredisclustertopology* topology = NULL;
    if (!xredisClientConfigInit(&factory.Config) || !xredisClientInitConfigInit(&factory.Setup) ||
        !xredisClusterRouteConfigInit(&routing) || !xredisClusterNodesConfigInit(&config)) return false;
    factory.Setup.Mode = XREDIS_INIT_RESP2;
    config.Protocol = XREDIS_RESP2;
    config.Authorize = authorize;
    config.Connect = connectNode;
    config.Data = &factory;
    if (xredisClusterTopologyCreate(reply, XREDIS_CLUSTER_LEGACY_SLOTS, NULL, &topology) != XREDIS_CLUSTER_VALUE)
        return false;
    xredisclusternodes* cache = NULL;
    if (xredisClusterNodesCreate(engine, 0, &config, &cache) != XREDIS_ADMISSION_ACCEPTED) {
        xredisClusterTopologyRelease(topology);
        return false;
    }
    xredisclusteraddress key = {.Host = {(const uint8*)"h", 1}, .Port = 6379, .Slot = 42};
    routing.GetPool = xredisClusterNodesGetPool;
    routing.Data = cache;
    if (scenario == 1) key.Slot = 15880;
    bool ok = scenario != 2 || prime(cache, &key);
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        if (scenario == 0) {
            xredisclusternodes* copy = NULL;
            ok = xredisClusterNodesCreate(engine, 0, &config, &copy) == XREDIS_ADMISSION_ACCEPTED && closeCache(copy);
        } else if (scenario == 3) {
            ok = denyRoute(topology, &routing);
        } else {
            xredispool* pool = NULL;
            xredisclusterpoolstatus status = xredisClusterNodesGetPool(&key, 5000, cache, &pool);
            ok = scenario == 1 ? status == XREDIS_CLUSTER_POOL_DENIED : status == XREDIS_CLUSTER_POOL_READY;
            if (status == XREDIS_CLUSTER_POOL_READY) xredisPoolRelease(pool);
        }
    }
    finish(before, start, output);
    xredisClusterTopologyRelease(topology);
    return closeCache(cache) && ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleNodes(xredisreply* reply, xvalue* engine, xvalue* address, size_t count, int scenario, RedisSample* output)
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
            ok = sample(reply, scope.engine, a.raw, count, scenario, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
