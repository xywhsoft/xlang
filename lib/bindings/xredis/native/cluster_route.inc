/* One retained callback group belongs to the serialized route. The selected
 * native pool reference transfers only when the provider returns READY. */
struct XL6RedisClusterRoute {
    xredisclusterroute* Native;
    XL6RedisClusterProvider Provider;
    void* Data;
    XL6RedisPoolOwner Owner;
    XL6RedisClusterNodes* Cache;
    bool Active;
};

static XL6RedisClusterAddress clusterAddress(const xredisclusteraddress* address)
{
    return (XL6RedisClusterAddress){address->Port, address->Slot, address->Tls, address->Reason};
}

int xl6RedisClusterOfferAddress(XL6RedisClusterPoolOffer* offer, XL6RedisClusterAddress* address, xbytesview* host)
{
    *address = clusterAddress(offer->Address);
    *host = offer->Address->Host;
    return 1;
}

bool xl6RedisClusterOfferSelect(XL6RedisClusterPoolOffer* offer, XL6RedisPool* pool)
{
    if (offer->Selected) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "Cluster pool already selected");
        return false;
    }
    if (!xredisPoolRetain(pool->Native)) return false;
    offer->Selected = pool->Native;
    return true;
}

static xredisclusterpoolstatus clusterProvider(const xredisclusteraddress* address,
    int64 remaining, ptr data, xredispool** output)
{
    XL6RedisClusterRoute* route = data;
    XL6RedisClusterPoolOffer offer = {address, remaining, NULL};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    xredisclusterpoolstatus status = XREDIS_CLUSTER_POOL_ERROR;
    if (xl6ErrorScopeBegin(&scope)) {
        status = route->Provider(&offer, route->Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) {
        xl6CallbackFailureRecordV1(result);
        status = XREDIS_CLUSTER_POOL_ERROR;
    }
    if (status == XREDIS_CLUSTER_POOL_READY) {
        if (!offer.Selected) return XREDIS_CLUSTER_POOL_ERROR;
        *output = offer.Selected;
    } else if (offer.Selected) {
        xredisPoolRelease(offer.Selected);
    }
    return status;
}

static XL6RedisClusterRouteConfig clusterRouteConfig(const xredisclusterrouteconfig* config)
{
    return (XL6RedisClusterRouteConfig){config->Size, config->MaxRedirects, config->MaxWaits,
        config->MaxArguments, config->MaxCommandBytes, config->MaxHostBytes, config->MaxStorageBytes,
        config->Timeout, config->RetryDelay, config->Tls};
}

int xl6RedisClusterRouteConfigInit(XL6RedisClusterRouteConfig* output)
{
    xredisclusterrouteconfig config;
    if (!xredisClusterRouteConfigInit(&config)) return 0;
    *output = clusterRouteConfig(&config);
    return 1;
}

static bool clusterRouteIdle(void* raw)
{
    const XL6RedisClusterRoute* route = raw;
    if (!route->Active) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "Cluster provider cannot reenter route");
    return false;
}

void xl6RedisClusterRouteDestroy(XL6RedisClusterRoute* route)
{
    if (!route) return;
    xredisClusterRouteDestroy(route->Native);
    if (route->Cache) xl6RedisClusterNodesRelease(route->Cache);
    else (void)route->Owner.Drop(route->Owner.reference.Data);
    xrtFree(route);
}

static int createClusterRoute(XL6RedisClusterRoute* route, const xredisclustertopology* topology,
    xbytesview origin, uint16 slot, const xbytesview* args, size_t count, const XL6RedisClusterRouteConfig* config,
    xredisclusterpoolproc selectPool, ptr context, XL6RedisClusterRoute** output)
{
    xredisclusterrouteconfig options = {config->Size, config->MaxRedirects, config->MaxWaits,
        config->MaxArguments, config->MaxCommandBytes, config->MaxHostBytes, config->MaxStorageBytes,
        config->Timeout, config->RetryDelay, config->Tls, selectPool, context};
    if (xredisClusterRouteCreate(topology, origin, slot, args, count, &options, &route->Native)
            != XREDIS_ADMISSION_ACCEPTED) {
        xerror* error = xrtTakeError();
        xl6RedisClusterRouteDestroy(route);
        xrtSetErrorTake(error);
        return -1;
    }
    *output = route;
    return 0;
}

int xl6RedisClusterRouteCreate(const xredisclustertopology* topology, xbytesview origin, uint16 slot,
    const xbytesview* args, size_t count, const XL6RedisClusterRouteConfig* config,
    XL6RedisClusterProvider provider, void* data, const XL6RedisPoolOwner* owner, XL6RedisClusterRoute** output)
{
    *output = NULL;
    XL6RedisClusterRoute* route = xrtCalloc(1, sizeof(*route));
    if (!route) return -1;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(route);
        return -1;
    }
    route->Provider = provider;
    route->Data = data;
    route->Owner = *owner;
    return createClusterRoute(route, topology, origin, slot, args, count, config, clusterProvider, route, output);
}

int xl6RedisClusterRouteNodes(const xredisclustertopology* topology, xbytesview origin, uint16 slot,
    const xbytesview* args, size_t count, const XL6RedisClusterRouteConfig* config,
    XL6RedisClusterNodes* cache, XL6RedisClusterRoute** output)
{
    *output = NULL;
    XL6RedisClusterRoute* route = xrtCalloc(1, sizeof(*route));
    if (!route) return -1;
    if (xl6RedisClusterNodesRetain(cache, &route->Cache) < 0) {
        xrtFree(route);
        return -1;
    }
    return createClusterRoute(route, topology, origin, slot, args, count, config,
        xredisClusterNodesGetPool, cache->Native, output);
}

int xl6RedisClusterRouteStep(XL6RedisClusterRoute* route)
{
    if (!clusterRouteIdle(route)) return XREDIS_CLUSTER_ROUTE_STEP_ERROR;
    route->Active = true;
    int status = xredisClusterRouteStep(route->Native);
    route->Active = false;
    return status;
}

int xl6RedisClusterRoutePending(XL6RedisClusterRoute* route, xfuture** output)
{
    if (!clusterRouteIdle(route)) return -1;
    xerror* saved = xrtTakeError();
    *output = xredisClusterRoutePending(route->Native);
    if (!*output && xrtGetError()) {
        xrtErrorFree(saved);
        return -1;
    }
    if (saved) xrtSetErrorTake(saved);
    return 0;
}

int xl6RedisClusterRouteNextWake(XL6RedisClusterRoute* route, double* output)
{
    if (!clusterRouteIdle(route)) return 0;
    *output = xredisClusterRouteNextWake(route->Native);
    return 1;
}

static XL6RedisClusterRouteResult clusterRouteResult(const xredisclusterrouteresult* result,
    xbytesview* host, xbytesview* attemptHost)
{
    *host = result->Address.Host;
    *attemptHost = result->AttemptAddress.Host;
    return (XL6RedisClusterRouteResult){result->Size, result->Status, clusterAddress(&result->Address),
        clusterAddress(&result->AttemptAddress), result->Attempts, result->Redirects, result->Moved,
        result->Asks, result->Waits, result->ProviderCalls, result->StorageBytes, result->Provider,
        result->Admission, result->AdmissionObserved, result->RequestObserved, result->UsedAsking,
        result->ControlReceived, requestResult(&result->Query), requestResult(&result->Control)};
}

int xl6RedisClusterRouteResult(XL6RedisClusterRoute* route, XL6RedisClusterRouteResult* output,
    xbytesview* host, xbytesview* attemptHost)
{
    if (!clusterRouteIdle(route)) return 0;
    xredisclusterrouteresult result = {.Size = sizeof(result)};
    if (!xredisClusterRouteResult(route->Native, &result)) return 0;
    *output = clusterRouteResult(&result, host, attemptHost);
    return 1;
}

/* Query is the prefix of both upstream result types. The retained native
 * future can outlive its route, including after a logical stop. Record its
 * actual shape before the caller can close the route. */
typedef struct RedisClusterNative {
    XL6RedisRequest Request;
    bool Asking;
} RedisClusterNative;

static int clusterNative(xfuture* future, bool asking, XL6RedisRequest** output)
{
    RedisClusterNative* observer = xrtCalloc(1, sizeof(*observer));
    if (!observer) {
        xrtFutureDestroy(future);
        return -1;
    }
    observer->Request.Future = future;
    observer->Asking = asking;
    *output = &observer->Request;
    return 0;
}

int xl6RedisClusterRouteResultFuture(XL6RedisClusterRoute* route, XL6RedisRequest** output)
{
    *output = NULL;
    if (!clusterRouteIdle(route)) return -1;
    xerror* saved = xrtTakeError();
    xfuture* future = xredisClusterRouteResultFuture(route->Native);
    if (!future && xrtGetError()) {
        xrtErrorFree(saved);
        return -1;
    }
    if (saved) xrtSetErrorTake(saved);
    if (!future) return 0;
    xredisclusterrouteresult result = {.Size = sizeof(result)};
    if (!xredisClusterRouteResult(route->Native, &result)) {
        xrtFutureDestroy(future);
        return -1;
    }
    return clusterNative(future, result.UsedAsking, output);
}

bool xl6RedisClusterNativeAsking(XL6RedisRequest* request)
{
    return ((RedisClusterNative*)request)->Asking;
}

int xl6RedisClusterNativePoll(XL6RedisRequest* request, XL6RedisAskingResult* output)
{
    if (xl6RedisClusterNativeAsking(request)) return xl6RedisAskingPoll(request, output);
    *output = (XL6RedisAskingResult){0};
    return xl6RedisRequestPoll(request, &output->Query);
}

int xl6RedisClusterNativeControlReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    return xl6RedisClusterNativeAsking(request) ? xl6RedisAskingControlReply(request, output) : 0;
}

bool xl6RedisClusterNativeRaiseControlCause(XL6RedisRequest* request)
{
    return !xl6RedisClusterNativeAsking(request) || xl6RedisAskingRaiseControlCause(request);
}

bool xl6RedisClusterRouteCancel(XL6RedisClusterRoute* route)
{
    return clusterRouteIdle(route) && xredisClusterRouteCancel(route->Native);
}

static bool releaseClusterRoute(void* raw) { xl6RedisClusterRouteDestroy(raw); return true; }
static bool traceClusterRoute(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6RedisClusterRoute* route = raw;
    return route->Cache || visit(route->Owner.reference, user);
}
const XL6_ForeignViewDescriptorV1 xl6RedisClusterRoutePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xredis.cluster.route", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseClusterRoute, .TraceRaw = traceClusterRoute, .RequestClose = clusterRouteIdle
};
REDIS_POLICY(ClusterPending, "xredis.cluster.pending", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(ClusterNative, "xredis.cluster.native", releaseRequest, 0);
