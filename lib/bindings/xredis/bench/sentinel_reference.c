#include "sentinel_reference.h"
#include <stdlib.h>
#include <string.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

typedef struct Factory {
    xevent* Ready;
    const xnetaddr* Address;
    xredisclientconfig Config;
    xredisclientinitconfig Setup;
} Factory;

static xredissentinelstatus connectOne(xnetengine* engine, int64 timeout, ptr data, xredisclient** output)
{
    Factory* factory = data;
    xredisclientinitconfig init = factory->Setup;
    init.Timeout = timeout;
    return xredisClientConnectInit(engine, factory->Address, 0, &factory->Config, &init, output)
        ? XREDIS_SENTINEL_OK : XREDIS_SENTINEL_FACTORY;
}

static xredissentinelstatus seed(xnetengine* engine, size_t index, int64 timeout, ptr data, xredisclient** output)
{
    if (index != 0) return XREDIS_SENTINEL_FACTORY;
    return connectOne(engine, timeout, data, output);
}

static bool expected(xredissentinelendpoint endpoint)
{
    return endpoint.Port == 6379 && endpoint.Host.Size == 4 && !memcmp(endpoint.Host.Data, "node", 4);
}

static xredissentinelstatus master(xnetengine* engine, const xredissentinelendpoint* endpoint,
    int64 timeout, ptr data, xredisclient** output)
{
    if (!expected(*endpoint)) return XREDIS_SENTINEL_FACTORY;
    return connectOne(engine, timeout, data, output);
}

static void setup(xredissentinelconfig* config, Factory* factory)
{
    config->Protocol = XREDIS_RESP2;
    config->SeedTimeout = 5000;
    config->Timeout = 15000;
    config->Service = XRT_BYTES_LITERAL("main");
    config->ConnectSeed = seed;
    config->ConnectMaster = master;
    config->Data = factory;
}

static void notify(xredispool* pool, const xredissentinelpoolinfo* info, ptr data)
{
    (void)pool;
    if (info->Phase == XREDIS_SENTINEL_POOL_ONLINE) xrtEventSet(((Factory*)data)->Ready);
}

static void finish(RedisSample before, double start, RedisSample* output)
{
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
}

static bool discover(xnetengine* engine, Factory* factory)
{
    xredissentinelconfig config;
    if (!xredisSentinelConfigInit(&config)) return false;
    setup(&config, factory);
    xredissentineldiscovery* discovery = NULL;
    if (xredisSentinelDiscoveryCreate(engine, &config, &discovery) != XREDIS_ADMISSION_ACCEPTED) return false;
    xredissentinelstep step;
    while ((step = xredisSentinelDiscoveryStep(discovery)) != XREDIS_SENTINEL_DONE) {
        if (step == XREDIS_SENTINEL_STEP_ERROR) break;
        if (step == XREDIS_SENTINEL_WAIT) {
            xfuture* pending = xredisSentinelDiscoveryPending(discovery);
            if (pending) {
                xwaitresult wait = xrtFutureWaitFor(pending, 5000);
                xrtFutureDestroy(pending);
                if (wait != XWAIT_OK) break;
            } else xrtSleep(1);
        }
    }
    xredisclient* client = NULL;
    xredissentinelresult result = {.Size = sizeof(result)};
    bool ok = step == XREDIS_SENTINEL_DONE && xredisSentinelDiscoveryResult(discovery, &result) &&
        result.Status == XREDIS_SENTINEL_OK && expected(result.Endpoint) &&
        xredisSentinelDiscoveryTakeClient(discovery, &client);
    xredisSentinelDiscoveryDestroy(discovery);
    if (!ok) return false;
    xfuture* closed = xredisClientClosed(client);
    ok = xredisClientClose(client);
    xredisClientRelease(client);
    ok = ok && closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK;
    if (closed) xrtFutureDestroy(closed);
    return ok;
}

static bool maintain(xnetengine* engine, Factory* factory, size_t reads, RedisSample* output)
{
    xredispoolconfig config;
    xredissentinelpoolconfig options;
    if (!xredisPoolConfigInit(&config) || !xredisSentinelPoolConfigInit(&options)) return false;
    setup(&options.Discovery, factory);
    options.Notify = notify;
    factory->Ready = xrtEventCreate(false, false);
    if (!factory->Ready) return false;
    xredispool* pool = NULL;
    if (xredisSentinelPoolCreate(engine, 0, 1, &config, &options, &pool) != XREDIS_ADMISSION_ACCEPTED) {
        xrtEventDestroy(factory->Ready);
        return false;
    }
    bool ok = xrtEventWaitFor(factory->Ready, 5000) == XWAIT_OK;
    RedisSample before = {0};
    double start = 0;
    if (output) {
        xredisSampleHeap(&before);
        start = xrtTimer();
    }
    for (size_t i = 0; ok && i < reads; ++i) {
        xredissentinelpoolinfo info = {.Size = sizeof(info)};
        ok = xredisSentinelPoolInfo(pool, &info) && info.Generation == 1 && info.Port == 6379 &&
            info.Phase == XREDIS_SENTINEL_POOL_ONLINE;
    }
    if (output) finish(before, start, output);
    xfuture* closed = xredisPoolClosed(pool);
    bool closing = xredisPoolClose(pool);
    xredisPoolRelease(pool);
    /* The notification group still refers to the stack factory until closure. */
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(closed);
    xrtEventDestroy(factory->Ready);
    return ok && closing;
}

static bool sample(xnetengine* engine, const xnetaddr* address, size_t count, int scenario, RedisSample* output)
{
    Factory factory = {.Address = address};
    if (!xredisClientConfigInit(&factory.Config) || !xredisClientInitConfigInit(&factory.Setup)) return false;
    factory.Setup.Mode = XREDIS_INIT_RESP2;
    if (scenario == 2) return maintain(engine, &factory, count, output);
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; ok && i < count; ++i)
        ok = scenario == 0 ? discover(engine, &factory) : maintain(engine, &factory, 1, NULL);
    finish(before, start, output);
    return ok;
}

/* Only the common test harness crosses into xl to borrow the engine and
 * numeric address. The timed C region calls the upstream provider directly. */
int xredisSampleSentinel(xvalue* engine, xvalue* address, size_t count, int scenario, RedisSample* output)
{
    XL6_NativeHandleAccessV1 e = {0}, a = {0};
    XL6_ExecutionScopeV1 scope = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, key), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return 0;
    bool ok = false;
    if (xl6NativeHandleAccessBeginV1(xrtValueObjectGet(address, key), xl6NetAddressHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &a)) {
        if (xl6ExecutionResourceEnterV1(e.raw, true, &scope)) {
            ok = sample(scope.engine, a.raw, count, scenario, output);
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&a) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
