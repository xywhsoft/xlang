struct XL6RedisClusterClient {
    xredisclusterclient* Native;
    XL6RedisClusterNodes* Nodes;
    xvalue* EngineHandle;
    xatomic32 Views;
};

/* Only a synchronous acceptance has a wait result. Keep the exact XRT code
 * alongside the independently owned future, including on a failed wait. */
typedef struct RedisClusterOperation {
    XL6RedisRequest Request;
    xwaitresult Wait;
    bool Synchronous;
} RedisClusterOperation;

int xl6RedisClusterClientConfigInit(XL6RedisClusterClientConfig* output)
{
    xredisclusterclientconfig k;
    if (!xredisClusterClientConfigInit(&k)) return 0;
    *output = (XL6RedisClusterClientConfig){k.Size, k.MaxRequests, k.MaxCommandBytes, k.MaxStorageBytes,
        k.MaxSteps, k.RefreshMin, k.RefreshRetryMax, k.Refresh, clusterRouteConfig(&k.Route)};
    return 1;
}

int xl6RedisClusterClientCreate(xvalue* engine, uint64 affinity, XL6RedisClusterNodes* nodes,
    const xredisclusteraddress* seeds, size_t count, const XL6RedisClusterClientConfig* config,
    XL6RedisClusterClient** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 scope = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    XL6RedisClusterClient* client = NULL;
    xerror* failure = NULL;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool accepted = false;
    if (!entered) goto done;
    client = xrtCalloc(1, sizeof(*client));
    if (!client) goto done;
    client->EngineHandle = xrtValueRetain(handle);
    if (!client->EngineHandle || xl6RedisClusterNodesRetain(nodes, &client->Nodes) != 0) goto done;
    xrtAtomic32Init(&client->Views, 1);
    const XL6RedisClusterRouteConfig* route = &config->Route;
    xredisclusterclientconfig options = {config->Size, config->MaxRequests, config->MaxCommandBytes,
        config->MaxStorageBytes, config->MaxSteps, config->RefreshMin, config->RefreshRetryMax, config->Refresh,
        {route->Size, route->MaxRedirects, route->MaxWaits, route->MaxArguments, route->MaxCommandBytes,
         route->MaxHostBytes, route->MaxStorageBytes, route->Timeout, route->RetryDelay, route->Tls, NULL, NULL}};
    accepted = xredisClusterClientCreate(scope.engine, affinity, nodes->Native, seeds, count, &options,
        &client->Native) == XREDIS_ADMISSION_ACCEPTED;
done:
    if (!accepted) failure = xrtTakeError();
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (!failure) failure = xrtTakeError();
        else xrtErrorFree(xrtTakeError());
    } else if (accepted) {
        *output = client;
        return 0;
    }
    if (accepted) xl6RedisClusterClientRelease(client);
    else if (client) {
        xl6RedisClusterNodesRelease(client->Nodes);
        if (client->EngineHandle) xrtValueRelease(client->EngineHandle);
        xrtFree(client);
    }
    xrtSetErrorTake(failure);
    return -1;
}

int xl6RedisClusterClientRetain(XL6RedisClusterClient* client, XL6RedisClusterClient** output)
{
    if (!xredisClusterClientRetain(client->Native)) return -1;
    xrtAtomic32FetchAdd(&client->Views, 1, XMEMORY_RELAXED);
    *output = client;
    return 0;
}

void xl6RedisClusterClientRelease(XL6RedisClusterClient* client)
{
    if (!client) return;
    xredisclusterclient* native = client->Native;
    if (xrtAtomic32FetchSub(&client->Views, 1, XMEMORY_ACQ_REL) == 1) {
        xredisClusterClientClose(native);
        xl6RedisClusterNodesRelease(client->Nodes);
        xrtValueRelease(client->EngineHandle);
        xrtFree(client);
    }
    xredisClusterClientRelease(native);
}

int xl6RedisClusterClientRequestAllocate(XL6RedisRequest** output)
{
    *output = xrtCalloc(1, sizeof(RedisClusterOperation));
    return *output ? 0 : -1;
}

int xl6RedisClusterClientCall(XL6RedisClusterClient* client, uint16 slot,
    const xbytesview* args, size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    int status = xredisClusterClientCall(client->Native, slot, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ACCEPTED) ((RedisClusterOperation*)request)->Synchronous = false;
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClusterClientCallSync(XL6RedisClusterClient* client, uint16 slot,
    const xbytesview* args, size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisclusterwait result;
    int status = xredisClusterClientCallSync(client->Native, slot, args, count, timeout, &result);
    if (status == XREDIS_ADMISSION_ACCEPTED) {
        RedisClusterOperation* operation = (RedisClusterOperation*)request;
        operation->Synchronous = true;
        operation->Wait = result.Wait;
        request->Future = result.Future;
    }
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClusterClientWaitResult(XL6RedisRequest* request, int* output)
{
    RedisClusterOperation* operation = (RedisClusterOperation*)request;
    if (!request->Future || !operation->Synchronous) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "no accepted synchronous Cluster call");
        return 0;
    }
    *output = operation->Wait;
    return 1;
}

int xl6RedisClusterClientReady(XL6RedisClusterClient* client, xfuture** output)
{
    *output = xredisClusterClientReady(client->Native);
    return *output ? 0 : -1;
}

int xl6RedisClusterClientClosed(XL6RedisClusterClient* client, xfuture** output)
{
    *output = xredisClusterClientClosed(client->Native);
    return *output ? 0 : -1;
}

int xl6RedisClusterSignalPoll(xfuture* future, xredisclusterclientready* output)
{
    *output = (xredisclusterclientready){0};
    if (xrtFutureState(future) == XFUTURE_PENDING) return 0;
    const xredisclusterclientready* value = resolved(future);
    if (!value) return -1;
    *output = *value;
    return 1;
}

int xl6RedisClusterClientSnapshot(XL6RedisClusterClient* client, XL6RedisClusterMapSlot* slot)
{
    if (!clusterMapSlotAvailable(slot)) return XREDIS_CLUSTER_ERROR;
    return xredisClusterClientSnapshot(client->Native, &slot->Pending, &slot->Stale);
}

bool xl6RedisClusterClientInvalidate(XL6RedisClusterClient* client)
{
    return xredisClusterClientInvalidate(client->Native);
}

int xl6RedisClusterClientInfo(XL6RedisClusterClient* client, xredisclusterclientinfo* output)
{
    return xredisClusterClientInfo(client->Native, output);
}

bool xl6RedisClusterClientClose(XL6RedisClusterClient* client)
{
    return xredisClusterClientClose(client->Native);
}

int xl6RedisClusterClientPoll(XL6RedisRequest* request, XL6RedisClusterClientResult* output)
{
    *output = (XL6RedisClusterClientResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredisclusterclientresult* r = resolved(request->Future);
    if (!r) return -1;
    xbytesview host, attemptHost;
    *output = (XL6RedisClusterClientResult){r->Size, r->Status, r->Generation, r->QueueSeconds,
        r->TotalSeconds, r->RouteObserved, r->RefreshObserved, r->RefreshStatus,
        clusterRouteResult(&r->Route, &host, &attemptHost), r->Native != NULL};
    return 1;
}

/* Copy text only when requested. Both spans borrow the result future until
 * the foreign call completes and may refer to different redirected nodes. */
int xl6RedisClusterClientHosts(XL6RedisRequest* request, xbytesview* host, xbytesview* attemptHost)
{
    const xredisclusterclientresult* r = resolved(request->Future);
    if (!r) return 0;
    *host = r->Route.Address.Host;
    *attemptHost = r->Route.AttemptAddress.Host;
    return 1;
}

int xl6RedisClusterClientNative(XL6RedisRequest* request, XL6RedisRequest** output)
{
    *output = NULL;
    const xredisclusterclientresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Native ? clusterNative(xrtFutureRef(r->Native), r->Route.UsedAsking, output) : 0;
}

int xl6RedisClusterClientReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredisclusterclientresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Route.Query.Reply ? xl6RedisReplyRetain(r->Route.Query.Reply, output) : 0;
}

int xl6RedisClusterClientControlReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xredisclusterclientresult* r = resolved(request->Future);
    if (!r) return -1;
    return r->Route.Control.Reply ? xl6RedisReplyRetain(r->Route.Control.Reply, output) : 0;
}

bool xl6RedisClusterClientRaiseCause(XL6RedisRequest* request)
{
    const xredisclusterclientresult* r = resolved(request->Future);
    return r && raiseCause(r->Route.Query.Cause);
}

bool xl6RedisClusterClientRaiseControlCause(XL6RedisRequest* request)
{
    const xredisclusterclientresult* r = resolved(request->Future);
    return r && raiseCause(r->Route.Control.Cause);
}

static bool releaseClusterClient(void* raw) { xl6RedisClusterClientRelease(raw); return true; }
REDIS_POLICY(ClusterSignal, "xredis.cluster.signal", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(ClusterClientRequest, "xredis.cluster.client.request", releaseRequest, 0);
REDIS_POLICY(ClusterClient, "xredis.cluster.client", releaseClusterClient, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
