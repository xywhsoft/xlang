/* The worker borrows the factory group through Drop. The factories are
 * the first member so the same Discovery.Data is valid for all callbacks. */
typedef struct RedisSentinelMaintenance {
    RedisDiscoveryFactories Factories;
    XL6RedisPool* Pool;
    void (*Notify)(XL6RedisSentinelPoolEvent*, void*);
    void (*Drop)(void*);
} RedisSentinelMaintenance;

struct XL6RedisSentinelPoolEvent {
    XL6RedisPool* Pool;
    const xredissentinelpoolinfo* Info;
};

int xl6RedisSentinelPoolConfigInit(XL6RedisSentinelPoolConfig* output)
{
    xredissentinelpoolconfig options;
    if (!xredisSentinelPoolConfigInit(&options)) return 0;
    output->Size = options.Size;
    output->Discovery = discoveryConfig(&options.Discovery);
    output->MaxConnecting = options.MaxConnecting;
    output->RetryMin = options.RetryMin;
    output->RetryMax = options.RetryMax;
    return 1;
}

int xl6RedisSentinelPoolEventSnapshot(XL6RedisSentinelPoolEvent* event, xredissentinelpoolinfo* output)
{
    *output = *event->Info;
    return 1;
}

int xl6RedisSentinelPoolEventRetain(XL6RedisSentinelPoolEvent* event, XL6RedisPool** output)
{
    return xl6RedisPoolRetain(event->Pool, output);
}

static void sentinelPoolNotify(xredispool* pool, const xredissentinelpoolinfo* info, ptr data)
{
    RedisSentinelMaintenance* group = data;
    /* XRT publishes Pool->Native before scheduling the first notification. */
    (void)pool;
    XL6RedisSentinelPoolEvent event = {group->Pool, info};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        group->Notify(&event, group->Factories.Handlers.Data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) xl6CallbackFailureRecordV1(result);
}

static void sentinelPoolDrop(ptr data)
{
    RedisSentinelMaintenance* group = data;
    if (group->Drop) {
        xl6_error_scope scope = {0};
        xl6_error_result result;
        if (xl6ErrorScopeBegin(&scope)) {
            group->Drop(group->Factories.Handlers.Data);
            result = xl6ErrorScopeEnd(&scope);
        } else result = (xl6_error_result){false, xrtTakeError()};
        if (!result.ok) xl6CallbackFailureRecordV1(result);
    }
    if (group->Pool) releasePoolStorage(group->Pool);
    dropDiscoveryFactories(&group->Factories);
    xrtFree(group);
}

int xl6RedisSentinelPoolCreate(xvalue* engine, uint64 affinity, size_t count, const xredispoolconfig* config,
    const XL6RedisSentinelPoolConfig* options, xbytesview service, XL6RedisPoolSlot* slot,
    const XL6RedisSentinelPoolHandlers* handlers, const XL6RedisPoolOwner* owner)
{
    RedisPoolInput input = {0};
    if (!preparePool(&input, engine, NULL, 0, slot)) return XREDIS_ADMISSION_ERROR;
    xredissentinelpoolconfig native = {0};
    xredisadmission status = XREDIS_ADMISSION_ERROR;
    RedisSentinelMaintenance* group = xrtCalloc(1, sizeof(*group));
    XL6RedisDiscoveryHandlers pair = {handlers->Seed, handlers->Master, handlers->Data};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (group && prepareDiscovery(&group->Factories, handle, &options->Discovery,
            service, &pair, owner, &native.Discovery)) {
        group->Drop = handlers->Drop;
        group->Notify = handlers->Notify;
        if (handlers->Notify) {
            group->Pool = input.Owner;
            xrtAtomic32FetchAdd(&input.Owner->Storage, 1, XMEMORY_RELAXED);
            native.Notify = sentinelPoolNotify;
        }
        native.Size = options->Size;
        native.MaxConnecting = options->MaxConnecting;
        native.RetryMin = options->RetryMin;
        native.RetryMax = options->RetryMax;
        native.Drop = sentinelPoolDrop;
        status = xredisSentinelPoolCreate(input.Scope.engine, affinity, count, config, &native, &input.Owner->Native);
    }
    if (status != XREDIS_ADMISSION_ACCEPTED && group) {
        /* No worker owns the group and no user Drop was transferred. The
         * unpublished pool wrapper is discarded by publishPool below. */
        xerror* failure = xrtTakeError();
        dropDiscoveryFactories(&group->Factories);
        xrtFree(group);
        if (failure) xrtSetErrorTake(failure);
    }
    return publishPool(&input, NULL, 0, slot, status);
}

int xl6RedisSentinelPoolRefresh(XL6RedisPool* pool, int* admission)
{
    *admission = xredisSentinelPoolRefresh(pool->Native);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisSentinelPoolSetRefreshInterval(XL6RedisPool* pool, int64 interval, int* admission)
{
    *admission = xredisSentinelPoolSetRefreshInterval(pool->Native, interval);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisSentinelPoolInfo(XL6RedisPool* pool, xredissentinelpoolinfo* info)
{
    return xredisSentinelPoolInfo(pool->Native, info);
}

int xl6RedisSentinelEventConfigInit(xredissentineleventconfig* output)
{
    return xredisSentinelEventConfigInit(output);
}

int xl6RedisSentinelPoolListen(XL6RedisPool* pool, const xredissentineleventconfig* config, int* admission)
{
    *admission = xredisSentinelPoolListen(pool->Native, config);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisSentinelPoolEventInfo(XL6RedisPool* pool, xredissentineleventinfo* info)
{
    return xredisSentinelPoolEventInfo(pool->Native, info);
}
