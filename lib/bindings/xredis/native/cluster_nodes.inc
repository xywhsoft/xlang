/* One reference per language owner (including direct routes) and one held
 * through native Drop. Only the last owner starts fallback close. */
typedef struct RedisAuthorizing {
    uint64 Thread;
    struct RedisAuthorizing* Next;
} RedisAuthorizing;

struct XL6RedisClusterNodes {
    xredisclusternodes* Native;
    xatomic32 Views, References;
    XL6RedisClusterNodeHandlers Handlers;
    XL6RedisPoolOwner Owner;
    xvalue* EngineHandle;
    xmutex Gate;
    RedisAuthorizing* Active;
};

int xl6RedisClusterNodesConfigInit(XL6RedisClusterNodesConfig* output)
{
    xredisclusternodesconfig config;
    if (!xredisClusterNodesConfigInit(&config)) return 0;
    *output = (XL6RedisClusterNodesConfig){config.Size, config.MaxNodes, config.MaxHostBytes, config.MaxStorageBytes,
        config.ConnectionsPerNode, config.MaxConnections, config.MaxLookups, config.Pool, config.Protocol,
        config.MaxConnecting, config.AttemptTimeout, config.RetryMin, config.RetryMax};
    return 1;
}

static void releaseNodesStorage(XL6RedisClusterNodes* cache)
{
    if (xrtAtomic32FetchSub(&cache->References, 1, XMEMORY_ACQ_REL) == 1) xrtFree(cache);
}

int xl6RedisClusterNodesRetain(XL6RedisClusterNodes* cache, XL6RedisClusterNodes** output)
{
    *output = NULL;
    if (!xredisClusterNodesRetain(cache->Native)) return -1;
    xrtAtomic32FetchAdd(&cache->References, 1, XMEMORY_RELAXED);
    xrtAtomic32FetchAdd(&cache->Views, 1, XMEMORY_RELAXED);
    *output = cache;
    return 0;
}

void xl6RedisClusterNodesRelease(XL6RedisClusterNodes* cache)
{
    if (!cache) return;
    if (xrtAtomic32FetchSub(&cache->Views, 1, XMEMORY_ACQ_REL) == 1) xredisClusterNodesClose(cache->Native);
    xredisClusterNodesRelease(cache->Native);
    releaseNodesStorage(cache);
}

/* Refuse recursive policy calls on this cache only. The frames live on the
 * callers' stacks. Neither the policy nor native pool work runs under Gate. */
static bool nodesAuthorize(const xredisclusteraddress* address, ptr data)
{
    XL6RedisClusterNodes* cache = data;
    RedisAuthorizing frame = {xrtThreadCurrentId(), NULL};
    xrtMutexLock(&cache->Gate);
    for (RedisAuthorizing* p = cache->Active; p; p = p->Next) {
        if (p->Thread == frame.Thread) {
            xrtMutexUnlock(&cache->Gate);
            return false;
        }
    }
    frame.Next = cache->Active;
    cache->Active = &frame;
    xrtMutexUnlock(&cache->Gate);

    bool allowed = false;
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        xredisclusteraddress view = *address;
        allowed = cache->Handlers.Authorize(&view, cache->Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};

    xrtMutexLock(&cache->Gate);
    RedisAuthorizing** link = &cache->Active;
    while (*link != &frame) link = &(*link)->Next;
    *link = frame.Next;
    xrtMutexUnlock(&cache->Gate);
    if (!result.ok) {
        xl6CallbackFailureRecordV1(result);
        return false;
    }
    return allowed;
}

static bool nodesConnect(const xredisclusteraddress* address, xnetengine* engine, size_t slot, uint64 attempt,
    int64 timeout, ptr data, xredisclient** output)
{
    XL6RedisClusterNodes* cache = data;
    XL6RedisPoolConnectAttempt current = {slot, attempt, timeout, engine, cache->EngineHandle, NULL};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        xredisclusteraddress view = *address;
        cache->Handlers.Connect(&view, &current, cache->Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) xl6CallbackFailureRecordV1(result);
    if (!current.Client) return false;
    *output = current.Client;
    return true;
}

static void nodesDrop(ptr data)
{
    XL6RedisClusterNodes* cache = data;
    if (cache->Handlers.Drop) {
        xl6_error_scope scope = {0};
        xl6_error_result result;
        if (xl6ErrorScopeBegin(&scope)) {
            cache->Handlers.Drop(cache->Handlers.Data);
            result = xl6ErrorScopeEnd(&scope);
        } else result = (xl6_error_result){false, xrtTakeError()};
        if (!result.ok) xl6CallbackFailureRecordV1(result);
    }
    xrtMutexUnit(&cache->Gate);
    xrtValueRelease(cache->EngineHandle);
    (void)cache->Owner.Drop(cache->Owner.reference.Data);
    releaseNodesStorage(cache);
}

int xl6RedisClusterNodesCreate(xvalue* engine, uint64 affinity, const XL6RedisClusterNodesConfig* config,
    const XL6RedisClusterNodeHandlers* handlers, const XL6RedisPoolOwner* owner, XL6RedisClusterNodes** output)
{
    *output = NULL;
    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 scope = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    XL6RedisClusterNodes* cache = NULL;
    xerror* failure = NULL;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool held = false, initialized = false, accepted = false;
    if (!entered) goto done;
    cache = xrtCalloc(1, sizeof(*cache));
    if (!cache) goto done;
    initialized = xrtMutexInit(&cache->Gate);
    if (!initialized) goto done;
    cache->EngineHandle = xrtValueRetain(handle);
    if (!cache->EngineHandle || !owner->Hold(owner->reference.Data)) goto done;
    held = true;
    cache->Handlers = *handlers;
    cache->Owner = *owner;
    xrtAtomic32Init(&cache->Views, 1);
    xrtAtomic32Init(&cache->References, 2);
    xredisclusternodesconfig options = {config->Size, config->MaxNodes, config->MaxHostBytes, config->MaxStorageBytes,
        config->ConnectionsPerNode, config->MaxConnections, config->MaxLookups, config->Pool, config->Protocol,
        config->MaxConnecting, config->AttemptTimeout, config->RetryMin, config->RetryMax,
        nodesAuthorize, nodesConnect, nodesDrop, cache};
    accepted = xredisClusterNodesCreate(scope.engine, affinity, &options, &cache->Native) == XREDIS_ADMISSION_ACCEPTED;
done:
    if (!accepted) failure = xrtTakeError();
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (!failure) failure = xrtTakeError();
        else xrtErrorFree(xrtTakeError());
    } else if (accepted) {
        *output = cache;
        return 0;
    }
    if (accepted) xl6RedisClusterNodesRelease(cache);
    else if (cache) {
        if (held) (void)owner->Drop(owner->reference.Data);
        if (cache->EngineHandle) xrtValueRelease(cache->EngineHandle);
        if (initialized) xrtMutexUnit(&cache->Gate);
        xrtFree(cache);
    }
    xrtSetErrorTake(failure);
    return -1;
}

static xredisclusteraddress clusterAddressInput(const XL6RedisClusterAddress* address, xbytesview host)
{
    return (xredisclusteraddress){host, address->Port, address->Slot, address->Tls, address->Reason};
}

unsigned int xl6RedisClusterNodesGetPool(XL6RedisClusterNodes* cache, const XL6RedisClusterAddress* address,
    xbytesview host, int64 remaining, XL6RedisPoolSlot* slot)
{
    xrtErrorFree(slot->AdmissionError);
    slot->AdmissionError = NULL;
    if (slot->Pending || slot->Selected || slot->Selecting) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "pool slot in use");
        slot->AdmissionError = xrtTakeError();
        return XREDIS_CLUSTER_POOL_ERROR;
    }
    xredisclusteraddress key = clusterAddressInput(address, host);
    xerror* saved = xrtTakeError();
    slot->Selecting = true;
    xredisclusterpoolstatus status = xredisClusterNodesGetPool(&key, remaining, cache->Native, &slot->Selected);
    slot->Selecting = false;
    xrtErrorFree(slot->AdmissionError);
    slot->AdmissionError = xrtTakeError();
    if (saved) xrtSetErrorTake(saved);
    return status;
}

bool xl6RedisClusterNodesRetire(XL6RedisClusterNodes* cache, const XL6RedisClusterAddress* address, xbytesview host)
{
    xredisclusteraddress key = clusterAddressInput(address, host);
    return xredisClusterNodesRetire(cache->Native, &key);
}

int xl6RedisClusterNodesInfo(XL6RedisClusterNodes* cache, xredisclusternodesinfo* output)
{
    return xredisClusterNodesInfo(cache->Native, output);
}

bool xl6RedisClusterNodesClose(XL6RedisClusterNodes* cache)
{
    return xredisClusterNodesClose(cache->Native);
}

int xl6RedisClusterNodesClosed(XL6RedisClusterNodes* cache, xfuture** output)
{
    *output = xredisClusterNodesClosed(cache->Native);
    return *output ? 0 : -1;
}

static bool releaseNodes(void* raw) { xl6RedisClusterNodesRelease(raw); return true; }
REDIS_POLICY(ClusterNodes, "xredis.cluster.nodes", releaseNodes, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
