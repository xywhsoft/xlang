#include "refresh_reference.h"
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

/* The policy denies this fixture's seed before any network submission. */
static bool authorize(const xredisclusteraddress* address, ptr data)
{
    (void)data;
    return address->Host.Size == 1 && address->Host.Data[0] == 'h' &&
        address->Port == 6379 && !address->Tls && address->Slot != 0;
}

static bool connectNode(const xredisclusteraddress* endpoint, xnetengine* engine,
    size_t slot, uint64 attempt, int64 timeout, ptr data, xredisclient** client)
{
    (void)endpoint;
    (void)engine;
    (void)slot;
    (void)attempt;
    (void)timeout;
    (void)data;
    (void)client;
    abort();
}

static bool closeRefresh(xredisclusterrefresh* refresh)
{
    xfuture* stopped = xredisClusterRefreshClosed(refresh);
    bool ok = xredisClusterRefreshClose(refresh);
    xredisClusterRefreshRelease(refresh);
    if (!stopped || xrtFutureWaitFor(stopped, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(stopped);
    return ok;
}

static bool sample(xnetengine* engine, size_t count, int scenario, RedisSample* output)
{
    xredisclusternodesconfig config;
    xredisclusterrefreshconfig settings;
    if (!xredisClusterNodesConfigInit(&config) || !xredisClusterRefreshConfigInit(&settings)) return false;
    config.Authorize = authorize;
    config.Connect = connectNode;
    xredisclusternodes* nodes = NULL;
    if (xredisClusterNodesCreate(engine, 0, &config, &nodes) != XREDIS_ADMISSION_ACCEPTED) return false;
    xredisclusteraddress seed = {.Host = {(const uint8*)"h", 1}, .Port = 6379};
    xredisclusterrefresh* refresh = NULL;
    if (xredisClusterRefreshCreate(nodes, &seed, 1, &settings, &refresh) != XREDIS_ADMISSION_ACCEPTED) abort();
    xfuture* first = NULL;
    if (scenario == 1 && xredisClusterRefreshStart(refresh, false, &first) != XREDIS_ADMISSION_ACCEPTED) abort();
    bool ok = true;
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    for (size_t i = 0; ok && i < count; ++i) {
        if (scenario == 0) {
            xredisclusterrefresh* copy = NULL;
            ok = xredisClusterRefreshCreate(nodes, &seed, 1, &settings, &copy) == XREDIS_ADMISSION_ACCEPTED &&
                closeRefresh(copy);
        } else if (scenario == 3) {
            xredisclusterrefreshinfo info = {.Size = sizeof(info)};
            ok = xredisClusterRefreshInfo(refresh, &info) && info.Seeds == 1 && info.Dirty;
        } else {
            xfuture* future = NULL;
            ok = xredisClusterRefreshStart(refresh, false, &future) == XREDIS_ADMISSION_ACCEPTED;
            if (ok && scenario == 2) {
                ok = xredisClusterRefreshStep(refresh) == XREDIS_REFRESH_DONE &&
                    xrtFutureState(future) == XFUTURE_RESOLVED;
                const xredisclusterrefreshresult* result = ok ? xrtFutureValue(future) : NULL;
                ok = result && result->Status == XREDIS_REFRESH_POLICY && result->ProviderCalls == 1;
            }
            xrtFutureDestroy(future);
        }
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    xredisclusterrefreshinfo info = {.Size = sizeof(info)};
    if (scenario == 1) ok = ok && xredisClusterRefreshInfo(refresh, &info) && info.Coalesced == count;
    xrtFutureDestroy(first);
    if (!closeRefresh(refresh)) abort();
    xfuture* closed = xredisClusterNodesClosed(nodes);
    if (!xredisClusterNodesClose(nodes)) abort();
    xredisClusterNodesRelease(nodes);
    if (!closed || xrtFutureWaitFor(closed, 5000) != XWAIT_OK) abort();
    xrtFutureDestroy(closed);
    return ok;
}

int xredisSampleRefresh(xvalue* engine, size_t count, int scenario, RedisSample* output)
{
    XL6_NativeHandleAccessV1 e = {0};
    XL6_ExecutionScopeV1 scope = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, key), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return 0;
    bool ok = false;
    if (xl6ExecutionResourceEnterV1(e.raw, true, &scope)) {
        ok = sample(scope.engine, count, scenario, output);
        xl6ExecutionResourceLeaveV1(&scope);
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
