/* XRT borrows the factory group for the lifetime of the serialized discovery.
 * Each candidate uses the same private connection setup as the native pools. */
typedef struct RedisDiscoveryFactories {
    XL6RedisDiscoveryHandlers Handlers;
    XL6RedisPoolOwner Owner;
    xvalue* EngineHandle;
} RedisDiscoveryFactories;

struct XL6RedisDiscovery {
    xredissentineldiscovery* Native;
    bool Active;
    RedisDiscoveryFactories Factories;
};

typedef struct RedisMasterAttempt {
    XL6RedisPoolConnectAttempt Start;
    const xredissentinelendpoint* Endpoint;
} RedisMasterAttempt;

static XL6RedisSentinelConfig discoveryConfig(const xredissentinelconfig* config)
{
    return (XL6RedisSentinelConfig){config->Size, config->SeedCount, config->PreferredSeed,
        config->MaxRounds, config->MaxServiceBytes, config->MaxHostBytes, config->Timeout,
        config->SeedTimeout, config->RetryDelay, config->Protocol, config->Role};
}

int xl6RedisSentinelConfigInit(XL6RedisSentinelConfig* output)
{
    xredissentinelconfig config;
    if (!xredisSentinelConfigInit(&config)) return 0;
    *output = discoveryConfig(&config);
    return 1;
}

int xl6RedisSentinelEndpoint(XL6RedisPoolConnectAttempt* attempt, uint16* port, xbytesview* host)
{
    const xredissentinelendpoint* endpoint = ((RedisMasterAttempt*)attempt)->Endpoint;
    *port = endpoint->Port;
    *host = endpoint->Host;
    return 1;
}

static xredissentinelstatus discoveryConnect(RedisDiscoveryFactories* group,
    unsigned int (*connect)(XL6RedisPoolConnectAttempt*, void*),
    XL6RedisPoolConnectAttempt* attempt, xredisclient** output)
{
    xl6_error_scope scope = {0};
    xl6_error_result result;
    xredissentinelstatus status = XREDIS_SENTINEL_FACTORY;
    if (xl6ErrorScopeBegin(&scope)) {
        status = connect(attempt, group->Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) {
        xl6CallbackFailureRecordV1(result);
        status = XREDIS_SENTINEL_FACTORY;
    }
    if (status == XREDIS_SENTINEL_OK) {
        if (!attempt->Client) return XREDIS_SENTINEL_FACTORY;
        *output = attempt->Client;
    } else if (attempt->Client) {
        /* A failed factory transfers nothing, even if it already opened a client. */
        xredisClientClose(attempt->Client);
        xredisClientRelease(attempt->Client);
    }
    return status;
}

static xredissentinelstatus discoverySeed(xnetengine* engine, size_t seed, int64 timeout, ptr data,
    xredisclient** output)
{
    RedisDiscoveryFactories* group = data;
    XL6RedisPoolConnectAttempt attempt = {seed, 0, timeout, engine, group->EngineHandle, NULL};
    return discoveryConnect(group, group->Handlers.Seed, &attempt, output);
}

static xredissentinelstatus discoveryMaster(xnetengine* engine, const xredissentinelendpoint* endpoint,
    int64 timeout, ptr data, xredisclient** output)
{
    RedisDiscoveryFactories* group = data;
    RedisMasterAttempt attempt = {{0, 0, timeout, engine, group->EngineHandle, NULL}, endpoint};
    return discoveryConnect(group, group->Handlers.Master, &attempt.Start, output);
}

static void dropDiscoveryFactories(RedisDiscoveryFactories* group)
{
    if (group->EngineHandle) xrtValueRelease(group->EngineHandle);
    if (group->Owner.Drop) (void)group->Owner.Drop(group->Owner.reference.Data);
}

void xl6RedisSentinelDiscoveryDestroy(XL6RedisDiscovery* discovery)
{
    if (!discovery) return;
    xredisSentinelDiscoveryDestroy(discovery->Native);
    dropDiscoveryFactories(&discovery->Factories);
    xrtFree(discovery);
}

static bool prepareDiscovery(RedisDiscoveryFactories* group, xvalue* handle,
    const XL6RedisSentinelConfig* config, xbytesview service, const XL6RedisDiscoveryHandlers* handlers,
    const XL6RedisPoolOwner* owner, xredissentinelconfig* options)
{
    group->EngineHandle = xrtValueRetain(handle);
    if (!group->EngineHandle || !owner->Hold(owner->reference.Data)) return false;
    group->Owner = *owner;
    group->Handlers = *handlers;
    *options = (xredissentinelconfig){config->Size, service, config->SeedCount, config->PreferredSeed,
        config->MaxRounds, config->MaxServiceBytes, config->MaxHostBytes, config->Timeout,
        config->SeedTimeout, config->RetryDelay, config->Protocol, config->Role,
        discoverySeed, discoveryMaster, group};
    return true;
}

int xl6RedisSentinelDiscoveryCreate(xvalue* engine, const XL6RedisSentinelConfig* config, xbytesview service,
    const XL6RedisDiscoveryHandlers* handlers, const XL6RedisPoolOwner* owner, XL6RedisDiscovery** output)
{
    *output = NULL;
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 scope = {0};
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return -1;
    XL6RedisDiscovery* discovery = NULL;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &scope);
    bool accepted = false;
    if (entered) {
        xredissentinelconfig options;
        discovery = xrtCalloc(1, sizeof(*discovery));
        if (discovery && prepareDiscovery(&discovery->Factories, handle, config, service, handlers, owner, &options))
            accepted = xredisSentinelDiscoveryCreate(scope.engine, &options, &discovery->Native) == XREDIS_ADMISSION_ACCEPTED;
    }
    xerror* error = accepted ? NULL : xrtTakeError();
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    bool ended = xl6NativeHandleAccessEndV1(&access);
    if (accepted && ended) {
        *output = discovery;
        return 0;
    }
    if (accepted) error = xrtTakeError();
    xl6RedisSentinelDiscoveryDestroy(discovery);
    xrtSetErrorTake(error);
    return -1;
}

static bool discoveryIdle(void* raw)
{
    const XL6RedisDiscovery* discovery = raw;
    if (!discovery->Active) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "Sentinel discovery callback cannot reenter discovery");
    return false;
}

int xl6RedisSentinelDiscoveryStep(XL6RedisDiscovery* discovery)
{
    if (!discoveryIdle(discovery)) return XREDIS_SENTINEL_STEP_ERROR;
    discovery->Active = true;
    int step = xredisSentinelDiscoveryStep(discovery->Native);
    discovery->Active = false;
    return step;
}

int xl6RedisSentinelDiscoveryPending(XL6RedisDiscovery* discovery, xfuture** output)
{
    if (!discoveryIdle(discovery)) return -1;
    xerror* saved = xrtTakeError();
    *output = xredisSentinelDiscoveryPending(discovery->Native);
    if (!*output && xrtGetError()) {
        xrtErrorFree(saved);
        return -1;
    }
    if (saved) xrtSetErrorTake(saved);
    return 0;
}

int xl6RedisSentinelDiscoveryNextWake(XL6RedisDiscovery* discovery, double* output)
{
    if (!discoveryIdle(discovery)) return 0;
    *output = xredisSentinelDiscoveryNextWake(discovery->Native);
    return 1;
}

int xl6RedisSentinelDiscoveryResult(XL6RedisDiscovery* discovery, XL6RedisSentinelResult* output, xbytesview* host)
{
    if (!discoveryIdle(discovery)) return 0;
    xredissentinelresult result = {0};
    result.Size = sizeof(result);
    if (!xredisSentinelDiscoveryResult(discovery->Native, &result)) return 0;
    *output = (XL6RedisSentinelResult){result.Size, result.Status, result.Endpoint.Port,
        result.PreferredSeed, result.Rounds, result.SeedAttempts, result.MasterAttempts,
        result.UnknownReplies, result.StaleReplies, result.ReadyObserved, result.RequestObserved,
        result.ReadyStatus, result.RequestStatus};
    *host = result.Endpoint.Host;
    return 1;
}

int xl6RedisSentinelDiscoveryTakeClient(XL6RedisDiscovery* discovery, XL6RedisClient** output)
{
    if (!discoveryIdle(discovery)) return -1;
    /* Allocate before XRT commits the one-time transfer. */
    if (!allocateClient(output)) return -1;
    if (xredisSentinelDiscoveryTakeClient(discovery->Native, &(*output)->Native)) return 0;
    xrtFree(*output);
    *output = NULL;
    return -1;
}

bool xl6RedisSentinelDiscoveryCancel(XL6RedisDiscovery* discovery)
{
    return discoveryIdle(discovery) && xredisSentinelDiscoveryCancel(discovery->Native);
}

static bool releaseDiscovery(void* raw) { xl6RedisSentinelDiscoveryDestroy(raw); return true; }
static bool traceDiscovery(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6RedisDiscovery* discovery = raw;
    return visit(discovery->Factories.Owner.reference, user);
}

const XL6_ForeignViewDescriptorV1 xl6RedisDiscoveryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xredis.sentinel.discovery", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseDiscovery, .TraceRaw = traceDiscovery, .RequestClose = discoveryIdle
};
REDIS_POLICY(DiscoveryPending, "xredis.sentinel.pending", releaseObserver, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
