/* A non-VALUE redirect has no address. Never expose stale stack bytes. */
int xl6RedisClusterRedirectRead(const xredisreply* reply, size_t limit,
    int* status, XL6RedisClusterRedirect* output, xbytesview* host)
{
    xredisclusterredirect redirect = {0};
    *status = xredisClusterRedirectRead(reply, limit, &redirect);
    if (*status == XREDIS_CLUSTER_ERROR) return 0;
    *output = (XL6RedisClusterRedirect){redirect.Kind, redirect.Slot, redirect.Port, redirect.Endpoint};
    *host = redirect.Host;
    return 1;
}

struct XL6RedisClusterTopologySlot {
    xredisclustertopology* Pending;
    xerror* Cause;
};

int xl6RedisClusterTopologySlotAllocate(XL6RedisClusterTopologySlot** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisClusterTopologySlotDestroy(XL6RedisClusterTopologySlot* slot)
{
    if (!slot) return;
    if (slot->Pending) xredisClusterTopologyRelease(slot->Pending);
    if (slot->Cause) xrtErrorFree(slot->Cause);
    xrtFree(slot);
}

bool xl6RedisClusterTopologySlotRaiseCause(XL6RedisClusterTopologySlot* slot)
{
    return raiseCause(slot->Cause);
}

int xl6RedisClusterTopologySlotTake(XL6RedisClusterTopologySlot* slot, xredisclustertopology** output)
{
    *output = slot->Pending;
    if (!*output) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no pending Cluster topology");
        return -1;
    }
    slot->Pending = NULL;
    return 0;
}

int xl6RedisClusterTopologyCreate(xredisreply* reply, xredisclusterformat format,
    const xredisclusterlimits* limits, XL6RedisClusterTopologySlot* slot, int* status)
{
    if (slot->Pending) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "take the pending Cluster topology first");
        return 0;
    }
    if (slot->Cause) {
        xrtErrorFree(slot->Cause);
        slot->Cause = NULL;
    }
    *status = xredisClusterTopologyCreate(reply, format, limits, &slot->Pending);
    if (*status == XREDIS_CLUSTER_ERROR || *status == XREDIS_CLUSTER_MEMORY) slot->Cause = xrtTakeError();
    return 1;
}

int xl6RedisClusterTopologyRetain(xredisclustertopology* topology, xredisclustertopology** output)
{
    if (!xredisClusterTopologyRetain(topology)) return -1;
    *output = topology;
    return 0;
}

/* XRT writes the first member in place. Keep its borrowed strings alive with
 * one reference per active source. Reusing a node with the same snapshot needs
 * no allocation, text copy or extra reference count change. */
typedef struct RedisClusterNodeStorage {
    xredisclusternode Value;
    xredisclustertopology* Owner;
} RedisClusterNodeStorage;

int xl6RedisClusterNodeAllocate(xredisclusternode** output)
{
    RedisClusterNodeStorage* storage = xrtCalloc(1, sizeof(*storage));
    *output = storage ? &storage->Value : NULL;
    return storage ? 0 : -1;
}

void xl6RedisClusterNodeClear(xredisclusternode* node)
{
    RedisClusterNodeStorage* storage = (RedisClusterNodeStorage*)node;
    if (storage->Owner) xredisClusterTopologyRelease(storage->Owner);
    *storage = (RedisClusterNodeStorage){0};
}

void xl6RedisClusterNodeDestroy(xredisclusternode* node)
{
    if (!node) return;
    xl6RedisClusterNodeClear(node);
    xrtFree((RedisClusterNodeStorage*)node);
}

/* Retain before a change of owner. On a miss, XRT leaves the previous value
 * untouched and the tentative reference is discarded. */
static void finishClusterNode(RedisClusterNodeStorage* storage, xredisclustertopology* topology, bool found)
{
    if (found) {
        if (storage->Owner) xredisClusterTopologyRelease(storage->Owner);
        storage->Owner = topology;
    } else {
        xredisClusterTopologyRelease(topology);
    }
}

int xl6RedisClusterTopologyLookup(xredisclustertopology* topology, uint16 slot, xredisclusternode* node)
{
    RedisClusterNodeStorage* storage = (RedisClusterNodeStorage*)node;
    bool change = storage->Owner != topology;
    if (change && !xredisClusterTopologyRetain(topology)) return XREDIS_CLUSTER_ERROR;
    xredisclusterstatus status = xredisClusterTopologyLookup(topology, slot, node);
    if (change) finishClusterNode(storage, topology, status == XREDIS_CLUSTER_VALUE);
    return status;
}

bool xl6RedisClusterTopologyNode(xredisclustertopology* topology, size_t index, xredisclusternode* node)
{
    RedisClusterNodeStorage* storage = (RedisClusterNodeStorage*)node;
    bool change = storage->Owner != topology;
    if (change && !xredisClusterTopologyRetain(topology)) return false;
    bool found = xredisClusterTopologyNode(topology, index, node);
    if (change) finishClusterNode(storage, topology, found);
    return found;
}

static bool releaseClusterSlot(void* raw) { xl6RedisClusterTopologySlotDestroy(raw); return true; }
static bool releaseClusterTopology(void* raw) { xredisClusterTopologyRelease(raw); return true; }
static bool releaseClusterNode(void* raw) { xl6RedisClusterNodeDestroy(raw); return true; }
REDIS_POLICY(ClusterTopologySlot, "xredis.cluster.topology.slot", releaseClusterSlot, 0);
REDIS_POLICY(ClusterTopology, "xredis.cluster.topology", releaseClusterTopology, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(ClusterNode, "xredis.cluster.node", releaseClusterNode, 0);
