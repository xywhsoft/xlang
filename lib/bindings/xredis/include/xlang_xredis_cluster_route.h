#ifndef XLANG_XREDIS_CLUSTER_ROUTE_H
#define XLANG_XREDIS_CLUSTER_ROUTE_H

typedef struct XL6RedisClusterRoute XL6RedisClusterRoute;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterRoutePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterPendingPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClusterNativePolicy;

typedef struct XL6RedisClusterAddress {
    uint16 Port, Slot;
    bool Tls;
    xredisclusterredirectkind Reason;
} XL6RedisClusterAddress;

typedef struct XL6RedisClusterPoolOffer {
    const xredisclusteraddress* Address;
    int64 Remaining;
    xredispool* Selected;
} XL6RedisClusterPoolOffer;

typedef unsigned int (*XL6RedisClusterProvider)(XL6RedisClusterPoolOffer*, void*);

typedef struct XL6RedisClusterRouteConfig {
    size_t Size, MaxRedirects, MaxWaits, MaxArguments, MaxCommandBytes, MaxHostBytes, MaxStorageBytes;
    int64 Timeout, RetryDelay;
    bool Tls;
} XL6RedisClusterRouteConfig;

typedef struct XL6RedisClusterRouteResult {
    size_t Size;
    xredisclusterroutestatus Status;
    XL6RedisClusterAddress Address, AttemptAddress;
    size_t Attempts, Redirects, Moved, Asks, Waits, ProviderCalls, StorageBytes;
    xredisclusterpoolstatus Provider;
    xredisadmission Admission;
    bool AdmissionObserved, RequestObserved, UsedAsking, ControlReceived;
    XL6RedisRequestResult Query, Control;
} XL6RedisClusterRouteResult;

int xl6RedisClusterOfferAddress(XL6RedisClusterPoolOffer* offer, XL6RedisClusterAddress* address, xbytesview* host);
bool xl6RedisClusterOfferSelect(XL6RedisClusterPoolOffer* offer, XL6RedisPool* pool);
int xl6RedisClusterRouteConfigInit(XL6RedisClusterRouteConfig* output);
int xl6RedisClusterRouteCreate(const xredisclustertopology* topology, xbytesview origin, uint16 slot,
    const xbytesview* args, size_t count, const XL6RedisClusterRouteConfig* config,
    XL6RedisClusterProvider provider, void* data, const XL6RedisPoolOwner* owner, XL6RedisClusterRoute** output);
int xl6RedisClusterRouteStep(XL6RedisClusterRoute* route);
int xl6RedisClusterRoutePending(XL6RedisClusterRoute* route, xfuture** output);
int xl6RedisClusterRouteNextWake(XL6RedisClusterRoute* route, double* output);
int xl6RedisClusterRouteResult(XL6RedisClusterRoute* route, XL6RedisClusterRouteResult* output,
    xbytesview* host, xbytesview* attemptHost);
int xl6RedisClusterRouteResultFuture(XL6RedisClusterRoute* route, XL6RedisRequest** output);
bool xl6RedisClusterRouteCancel(XL6RedisClusterRoute* route);
void xl6RedisClusterRouteDestroy(XL6RedisClusterRoute* route);

bool xl6RedisClusterNativeAsking(XL6RedisRequest* request);
int xl6RedisClusterNativePoll(XL6RedisRequest* request, XL6RedisAskingResult* output);
int xl6RedisClusterNativeControlReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisClusterNativeRaiseControlCause(XL6RedisRequest* request);

#endif
