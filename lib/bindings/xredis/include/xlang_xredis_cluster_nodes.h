#ifndef XLANG_XREDIS_CLUSTER_NODES_H
#define XLANG_XREDIS_CLUSTER_NODES_H

typedef struct XL6RedisClusterNodes XL6RedisClusterNodes;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterNodesPolicy;

typedef struct XL6RedisClusterNodesConfig {
    size_t Size, MaxNodes, MaxHostBytes, MaxStorageBytes, ConnectionsPerNode, MaxConnections, MaxLookups;
    xredispoolconfig Pool;
    xredisprotocol Protocol;
    size_t MaxConnecting;
    int64 AttemptTimeout, RetryMin, RetryMax;
} XL6RedisClusterNodesConfig;

typedef struct XL6RedisClusterNodeHandlers {
    bool (*Authorize)(xredisclusteraddress*, void*);
    void (*Connect)(xredisclusteraddress*, XL6RedisPoolConnectAttempt*, void*);
    void (*Drop)(void*);
    void* Data;
} XL6RedisClusterNodeHandlers;

static inline xbytesview xl6RedisClusterEndpointHost(xredisclusteraddress* endpoint)
{
    return endpoint->Host;
}

int xl6RedisClusterNodesConfigInit(XL6RedisClusterNodesConfig* output);
int xl6RedisClusterNodesCreate(xvalue* engine, uint64 affinity, const XL6RedisClusterNodesConfig* config,
    const XL6RedisClusterNodeHandlers* handlers, const XL6RedisPoolOwner* owner, XL6RedisClusterNodes** output);
int xl6RedisClusterNodesRetain(XL6RedisClusterNodes* cache, XL6RedisClusterNodes** output);
void xl6RedisClusterNodesRelease(XL6RedisClusterNodes* cache);
unsigned int xl6RedisClusterNodesGetPool(XL6RedisClusterNodes* cache, const XL6RedisClusterAddress* address,
    xbytesview host, int64 remaining, XL6RedisPoolSlot* slot);
bool xl6RedisClusterNodesRetire(XL6RedisClusterNodes* cache, const XL6RedisClusterAddress* address, xbytesview host);
int xl6RedisClusterNodesInfo(XL6RedisClusterNodes* cache, xredisclusternodesinfo* output);
bool xl6RedisClusterNodesClose(XL6RedisClusterNodes* cache);
int xl6RedisClusterNodesClosed(XL6RedisClusterNodes* cache, xfuture** output);

int xl6RedisClusterRouteNodes(const xredisclustertopology* topology, xbytesview origin, uint16 slot,
    const xbytesview* args, size_t count, const XL6RedisClusterRouteConfig* config,
    XL6RedisClusterNodes* cache, XL6RedisClusterRoute** output);

#endif
