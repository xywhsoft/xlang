#ifndef XLANG_XREDIS_CLUSTER_TOPOLOGY_H
#define XLANG_XREDIS_CLUSTER_TOPOLOGY_H

typedef struct XL6RedisClusterTopologySlot XL6RedisClusterTopologySlot;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterTopologySlotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterTopologyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterNodePolicy;

typedef struct XL6RedisClusterRedirect {
    xredisclusterredirectkind Kind;
    uint16 Slot, Port;
    xredisclusterendpoint Endpoint;
} XL6RedisClusterRedirect;

static inline int xl6RedisClusterKeySlot(xbytesview key, uint16* slot)
{
    return xredisClusterKeySlot(key, slot);
}

static inline int xl6RedisClusterLimitsInit(xredisclusterlimits* output)
{
    return xredisClusterLimitsInit(output);
}

int xl6RedisClusterRedirectRead(const xredisreply* reply, size_t limit,
    int* status, XL6RedisClusterRedirect* output, xbytesview* host);

int xl6RedisClusterTopologySlotAllocate(XL6RedisClusterTopologySlot** output);
void xl6RedisClusterTopologySlotDestroy(XL6RedisClusterTopologySlot* slot);
bool xl6RedisClusterTopologySlotRaiseCause(XL6RedisClusterTopologySlot* slot);
int xl6RedisClusterTopologySlotTake(XL6RedisClusterTopologySlot* slot, xredisclustertopology** output);
int xl6RedisClusterTopologyCreate(xredisreply* reply, xredisclusterformat format,
    const xredisclusterlimits* limits, XL6RedisClusterTopologySlot* slot, int* status);
int xl6RedisClusterTopologyRetain(xredisclustertopology* topology, xredisclustertopology** output);

static inline int xl6RedisClusterTopologyInfo(const xredisclustertopology* topology, xredisclustertopologyinfo* info)
{
    return xredisClusterTopologyInfo(topology, info);
}

static inline int xl6RedisClusterTopologyRange(const xredisclustertopology* topology,
    size_t index, xredisclusterrange* output)
{
    return xredisClusterTopologyRange(topology, index, output);
}

int xl6RedisClusterTopologyLookup(xredisclustertopology* topology, uint16 slot, xredisclusternode* node);
bool xl6RedisClusterTopologyNode(xredisclustertopology* topology, size_t index, xredisclusternode* node);
int xl6RedisClusterNodeAllocate(xredisclusternode** output);
void xl6RedisClusterNodeClear(xredisclusternode* node);
void xl6RedisClusterNodeDestroy(xredisclusternode* node);

static inline xbytesview xl6RedisClusterNodeId(xredisclusternode* node) { return node->Id; }
static inline xbytesview xl6RedisClusterNodeHost(xredisclusternode* node) { return node->Host; }
static inline xbytesview xl6RedisClusterNodeIp(xredisclusternode* node) { return node->Ip; }
static inline xbytesview xl6RedisClusterNodeHostname(xredisclusternode* node) { return node->Hostname; }
static inline xbytesview xl6RedisClusterNodeRoleText(xredisclusternode* node) { return node->RoleText; }
static inline xbytesview xl6RedisClusterNodeHealthText(xredisclusternode* node) { return node->HealthText; }

#endif
