#include "cluster_reference.h"
#include <string.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static xredisclusterpoolstatus decline(const xredisclusteraddress* address, int64 remaining,
    ptr data, xredispool** pool)
{
    (void)data;
    (void)pool;
    return address->Port == 6379 && remaining > 0 ? XREDIS_CLUSTER_POOL_DENIED : XREDIS_CLUSTER_POOL_ERROR;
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

int xredisSampleCluster(xredisreply* reply, size_t count, int scenario, RedisSample* output)
{
    RedisSample before, after;
    xbytesview key = {(const uint8*)"profile:{user:42}", 17};
    xredisclusterrouteconfig config;
    xredisclustertopology* topology = NULL;
    xredisclusternode node = {0};
    if (!xredisClusterRouteConfigInit(&config)) return 0;
    config.GetPool = decline;
    if (xredisClusterTopologyCreate(reply, XREDIS_CLUSTER_LEGACY_SLOTS, NULL, &topology) != XREDIS_CLUSTER_VALUE)
        return 0;
    bool ok = true;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; i < count && ok; ++i) {
        if (scenario == 0) {
            uint16 slot;
            ok = xredisClusterKeySlot(key, &slot) && slot == 15880;
        } else if (scenario == 1) {
            ok = xredisClusterTopologyLookup(topology, 15880, &node) == XREDIS_CLUSTER_VALUE && node.Port == 6379;
        } else if (scenario == 2) {
            xredisclustertopology* copy = NULL;
            ok = xredisClusterTopologyCreate(reply, XREDIS_CLUSTER_LEGACY_SLOTS, NULL, &copy) == XREDIS_CLUSTER_VALUE;
            if (ok) xredisClusterTopologyRelease(copy);
        } else {
            ok = denyRoute(topology, &config);
        }
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(&after);
    xredisClusterTopologyRelease(topology);
    *output = (RedisSample){elapsed, after.Allocations - before.Allocations, after.Reallocations - before.Reallocations};
    return ok;
}
