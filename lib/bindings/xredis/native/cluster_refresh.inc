/* Keep one language reference to Nodes while this coordinator is reachable.
 * XRT's own Nodes reference alone would not prevent the fallback close on
 * last language release. Independent maps and settled results need neither. */
struct XL6RedisClusterRefresh {
    xredisclusterrefresh* Native;
    XL6RedisClusterNodes* Nodes;
    xatomic32 Views;
};

int xl6RedisClusterMapSlotAllocate(XL6RedisClusterMapSlot** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisClusterMapSlotDestroy(XL6RedisClusterMapSlot* slot)
{
    if (!slot) return;
    xredisClusterMapRelease(slot->Pending);
    xrtFree(slot);
}

int xl6RedisClusterMapSlotTake(XL6RedisClusterMapSlot* slot, xredisclustermap** output)
{
    *output = slot->Pending;
    if (!*output) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no pending Cluster map");
        return -1;
    }
    slot->Pending = NULL;
    return 0;
}

static bool clusterMapSlotAvailable(XL6RedisClusterMapSlot* slot)
{
    if (!slot->Pending) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "take the pending Cluster map first");
    return false;
}

int xl6RedisClusterMapRetain(xredisclustermap* map, xredisclustermap** output)
{
    if (!xredisClusterMapRetain(map)) return -1;
    *output = map;
    return 0;
}

int xl6RedisClusterMapInfo(const xredisclustermap* map, XL6RedisClusterMapInfo* info, xbytesview* host)
{
    xredisclustermapinfo native = {.Size = sizeof(native)};
    if (!xredisClusterMapInfo(map, &native)) return 0;
    *info = (XL6RedisClusterMapInfo){native.Size, native.Generation, native.Epoch,
        clusterAddress(&native.Origin), native.StorageBytes};
    *host = native.Origin.Host;
    return 1;
}

int xl6RedisClusterMapTopology(const xredisclustermap* map, xredisclustertopology** output)
{
    xredisclustermapinfo native = {.Size = sizeof(native)};
    if (!xredisClusterMapInfo(map, &native)) return -1;
    return xl6RedisClusterTopologyRetain(native.Topology, output);
}

int xl6RedisClusterRefreshCreate(XL6RedisClusterNodes* nodes, const xredisclusteraddress* seeds, size_t count,
    const xredisclusterrefreshconfig* config, XL6RedisClusterRefresh** output)
{
    *output = NULL;
    XL6RedisClusterRefresh* refresh = xrtCalloc(1, sizeof(*refresh));
    if (!refresh) return -1;
    if (xl6RedisClusterNodesRetain(nodes, &refresh->Nodes) != 0 ||
        xredisClusterRefreshCreate(nodes->Native, seeds, count, config, &refresh->Native) != XREDIS_ADMISSION_ACCEPTED) {
        xerror* error = xrtTakeError();
        xl6RedisClusterNodesRelease(refresh->Nodes);
        xrtFree(refresh);
        xrtSetErrorTake(error);
        return -1;
    }
    xrtAtomic32Init(&refresh->Views, 1);
    *output = refresh;
    return 0;
}

int xl6RedisClusterRefreshRetain(XL6RedisClusterRefresh* refresh, XL6RedisClusterRefresh** output)
{
    if (!xredisClusterRefreshRetain(refresh->Native)) return -1;
    xrtAtomic32FetchAdd(&refresh->Views, 1, XMEMORY_RELAXED);
    *output = refresh;
    return 0;
}

void xl6RedisClusterRefreshRelease(XL6RedisClusterRefresh* refresh)
{
    if (!refresh) return;
    xredisclusterrefresh* native = refresh->Native;
    if (xrtAtomic32FetchSub(&refresh->Views, 1, XMEMORY_ACQ_REL) == 1) {
        xredisClusterRefreshClose(native);
        xl6RedisClusterNodesRelease(refresh->Nodes);
        xrtFree(refresh);
    }
    xredisClusterRefreshRelease(native);
}

int xl6RedisClusterRefreshStart(XL6RedisClusterRefresh* refresh, bool force, XL6RedisRequest* output)
{
    if (!prepareRequest(output)) return XREDIS_ADMISSION_ERROR;
    int status = xredisClusterRefreshStart(refresh->Native, force, &output->Future);
    if (status == XREDIS_ADMISSION_ERROR) output->AdmissionError = xrtTakeError();
    return status;
}

bool xl6RedisClusterRefreshInvalidate(XL6RedisClusterRefresh* refresh)
{
    return xredisClusterRefreshInvalidate(refresh->Native);
}

int xl6RedisClusterRefreshDiscover(XL6RedisClusterRefresh* refresh, const xredisclustermap* map)
{
    return xredisClusterRefreshDiscover(refresh->Native, map);
}

int xl6RedisClusterRefreshStep(XL6RedisClusterRefresh* refresh)
{
    return xredisClusterRefreshStep(refresh->Native);
}

int xl6RedisClusterRefreshPending(XL6RedisClusterRefresh* refresh, xfuture** output)
{
    *output = xredisClusterRefreshPending(refresh->Native);
    return 0;
}

double xl6RedisClusterRefreshNextWake(XL6RedisClusterRefresh* refresh)
{
    return xredisClusterRefreshNextWake(refresh->Native);
}

int xl6RedisClusterRefreshSnapshot(XL6RedisClusterRefresh* refresh, XL6RedisClusterMapSlot* slot)
{
    if (!clusterMapSlotAvailable(slot)) return XREDIS_CLUSTER_ERROR;
    return xredisClusterRefreshSnapshot(refresh->Native, &slot->Pending, &slot->Stale);
}

int xl6RedisClusterRefreshInfo(XL6RedisClusterRefresh* refresh, xredisclusterrefreshinfo* output)
{
    return xredisClusterRefreshInfo(refresh->Native, output);
}

bool xl6RedisClusterRefreshClose(XL6RedisClusterRefresh* refresh)
{
    return xredisClusterRefreshClose(refresh->Native);
}

int xl6RedisClusterRefreshClosed(XL6RedisClusterRefresh* refresh, xfuture** output)
{
    *output = xredisClusterRefreshClosed(refresh->Native);
    return *output ? 0 : -1;
}

/* QueryObserved describes the published result. A late native reply is
 * available separately, without changing this snapshot. */
int xl6RedisClusterRefreshPoll(XL6RedisRequest* request, XL6RedisClusterRefreshResult* output)
{
    *output = (XL6RedisClusterRefreshResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredisclusterrefreshresult* r = resolved(request->Future);
    if (!r) return -1;
    *output = (XL6RedisClusterRefreshResult){r->Size, r->Status, r->Epoch, r->Generation,
        r->Attempts, r->Waits, r->ProviderCalls, r->Published, r->StaleAtPublish, r->QueryObserved,
        r->Provider, r->Admission, r->Parse, clusterAddress(&r->Origin), requestResult(&r->Query),
        r->Native != NULL, r->Map != NULL};
    return 1;
}

int xl6RedisClusterRefreshOrigin(XL6RedisRequest* request, XL6RedisClusterAddress* address, xbytesview* host)
{
    const xredisclusterrefreshresult* r = resolved(request->Future);
    if (!r) return 0;
    *address = clusterAddress(&r->Origin);
    *host = r->Origin.Host;
    return 1;
}

int xl6RedisClusterRefreshMap(XL6RedisRequest* request, xredisclustermap** output)
{
    *output = NULL;
    const xredisclusterrefreshresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Map ? xl6RedisClusterMapRetain(r->Map, output) : 0;
}

int xl6RedisClusterRefreshNative(XL6RedisRequest* request, XL6RedisRequest** output)
{
    *output = NULL;
    const xredisclusterrefreshresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Native ? clusterNative(xrtFutureRef(r->Native), false, output) : 0;
}

int xl6RedisClusterRefreshReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredisclusterrefreshresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Query.Reply ? xl6RedisReplyRetain(r->Query.Reply, output) : 0;
}

bool xl6RedisClusterRefreshRaiseCause(XL6RedisRequest* request)
{
    const xredisclusterrefreshresult* r = resolved(request->Future);
    return r && raiseCause(r->Query.Cause);
}

static bool releaseClusterMap(void* raw) { xredisClusterMapRelease(raw); return true; }
static bool releaseClusterMapSlot(void* raw) { xl6RedisClusterMapSlotDestroy(raw); return true; }
static bool releaseClusterRefresh(void* raw) { xl6RedisClusterRefreshRelease(raw); return true; }
REDIS_POLICY(ClusterMap, "xredis.cluster.map", releaseClusterMap, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(ClusterMapSlot, "xredis.cluster.map.slot", releaseClusterMapSlot, 0);
REDIS_POLICY(ClusterRefreshRequest, "xredis.cluster.refresh.request", releaseRequest, 0);
REDIS_POLICY(ClusterRefresh, "xredis.cluster.refresh", releaseClusterRefresh, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
