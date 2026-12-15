#ifndef XLANG_XREDIS_CLUSTER_REFRESH_H
#define XLANG_XREDIS_CLUSTER_REFRESH_H

typedef struct XL6RedisClusterRefresh XL6RedisClusterRefresh;
typedef struct XL6RedisClusterMapSlot {
    xredisclustermap* Pending;
    bool Stale;
} XL6RedisClusterMapSlot;

typedef struct XL6RedisClusterMapInfo {
    size_t Size;
    uint64 Generation, Epoch;
    XL6RedisClusterAddress Origin;
    size_t StorageBytes;
} XL6RedisClusterMapInfo;

typedef struct XL6RedisClusterRefreshResult {
    size_t Size;
    xredisclusterrefreshstatus Status;
    uint64 Epoch, Generation;
    size_t Attempts, Waits, ProviderCalls;
    bool Published, StaleAtPublish, QueryObserved;
    xredisclusterpoolstatus Provider;
    xredisadmission Admission;
    xredisclusterstatus Parse;
    XL6RedisClusterAddress Origin;
    XL6RedisRequestResult Query;
    bool HasNative, HasMap;
} XL6RedisClusterRefreshResult;

extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterRefreshPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterRefreshRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterMapPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterMapSlotPolicy;

int xl6RedisClusterMapSlotAllocate(XL6RedisClusterMapSlot** output);
void xl6RedisClusterMapSlotDestroy(XL6RedisClusterMapSlot* slot);
int xl6RedisClusterMapSlotTake(XL6RedisClusterMapSlot* slot, xredisclustermap** output);
int xl6RedisClusterMapRetain(xredisclustermap* map, xredisclustermap** output);
int xl6RedisClusterMapInfo(const xredisclustermap* map, XL6RedisClusterMapInfo* info, xbytesview* host);
int xl6RedisClusterMapTopology(const xredisclustermap* map, xredisclustertopology** output);

static inline int xl6RedisClusterRefreshConfigInit(xredisclusterrefreshconfig* output)
{
    return xredisClusterRefreshConfigInit(output);
}

int xl6RedisClusterRefreshCreate(XL6RedisClusterNodes* nodes, const xredisclusteraddress* seeds, size_t count,
    const xredisclusterrefreshconfig* config, XL6RedisClusterRefresh** output);
int xl6RedisClusterRefreshRetain(XL6RedisClusterRefresh* refresh, XL6RedisClusterRefresh** output);
void xl6RedisClusterRefreshRelease(XL6RedisClusterRefresh* refresh);
int xl6RedisClusterRefreshStart(XL6RedisClusterRefresh* refresh, bool force, XL6RedisRequest* output);
bool xl6RedisClusterRefreshInvalidate(XL6RedisClusterRefresh* refresh);
int xl6RedisClusterRefreshDiscover(XL6RedisClusterRefresh* refresh, const xredisclustermap* map);
int xl6RedisClusterRefreshStep(XL6RedisClusterRefresh* refresh);
int xl6RedisClusterRefreshPending(XL6RedisClusterRefresh* refresh, xfuture** output);
double xl6RedisClusterRefreshNextWake(XL6RedisClusterRefresh* refresh);
int xl6RedisClusterRefreshSnapshot(XL6RedisClusterRefresh* refresh, XL6RedisClusterMapSlot* slot);
int xl6RedisClusterRefreshInfo(XL6RedisClusterRefresh* refresh, xredisclusterrefreshinfo* output);
bool xl6RedisClusterRefreshClose(XL6RedisClusterRefresh* refresh);
int xl6RedisClusterRefreshClosed(XL6RedisClusterRefresh* refresh, xfuture** output);

int xl6RedisClusterRefreshPoll(XL6RedisRequest* request, XL6RedisClusterRefreshResult* output);
int xl6RedisClusterRefreshOrigin(XL6RedisRequest* request, XL6RedisClusterAddress* address, xbytesview* host);
int xl6RedisClusterRefreshMap(XL6RedisRequest* request, xredisclustermap** output);
int xl6RedisClusterRefreshNative(XL6RedisRequest* request, XL6RedisRequest** output);
int xl6RedisClusterRefreshReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisClusterRefreshRaiseCause(XL6RedisRequest* request);

#endif
