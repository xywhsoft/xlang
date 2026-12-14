#include "dial_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>

void xredisSampleHeap(RedisSample* output)
{
    xmemdebugsnapshot snapshot;
    xrtMemDebugSnapshot(&snapshot);
    *output = (RedisSample){0, snapshot.AllocCount, snapshot.ReallocCount};
}

static bool shutdownClient(xredisclient* client)
{
    bool ok = xredisClientClose(client);
    xfuture* closed = xredisClientClosed(client);
    ok = ok && closed && xrtFutureWaitFor(closed, 5000) == XWAIT_OK;
    xrtFutureDestroy(closed);
    return ok;
}

static bool sample(xnetengine* engine, xnetresolver* resolver, xnetaddrlist* addresses, uint16 port,
                   size_t count, bool byHost, RedisSample* output)
{
    xredisclientdialconfig policy;
    if (!xredisClientDialConfigInit(&policy)) return false;
    policy.Family = XNET_FAMILY_IPV4;
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; i < count && ok; ++i) {
        xredisclient* client = NULL;
        ok = byHost ? xredisClientDial(engine, resolver, XRT_STR_LITERAL("localhost"), port,
                                       0, NULL, NULL, &policy, &client)
                    : xredisClientDialAddresses(engine, addresses, 0, NULL, NULL, &policy, &client);
        if (!ok) break;
        xfuture* ready = xredisClientReady(client);
        xfutureresult value;
        const xredisreadyresult* result = ready && xrtFutureWaitFor(ready, 5000) == XWAIT_OK &&
            xrtFutureResult(ready, &value) && value.State == XFUTURE_RESOLVED ? value.Value : NULL;
        ok = result && result->Status == XREDIS_READY_OK && result->Negotiated && result->Protocol == XREDIS_RESP3;
        xrtFutureDestroy(ready);
        ok = shutdownClient(client) && ok;
        xredisClientRelease(client);
    }
    double elapsed = xrtTimer() - start;
    xredisSampleHeap(output);
    output->Elapsed = elapsed;
    output->Allocations -= before.Allocations;
    output->Reallocations -= before.Reallocations;
    return ok;
}

/* Borrow the common fixture once before timing the direct C calls. */
int xredisSampleDial(xvalue* engine, xvalue* resolver, xvalue* addresses,
                     uint16 port, size_t count, bool byHost, RedisSample* output)
{
    XL6_NativeHandleAccessV1 e = {0}, endpoint = {0};
    XL6_ExecutionScopeV1 scope = {0}, dns = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(engine, key), xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &e)) return 0;
    bool ok = false;
    const XL6_NativeHandlePolicyV1* policy = byHost ? xl6NetResolverHandlePolicyV1Get()
                                                   : xl6NetAddressListHandlePolicyV1Get();
    if (xl6NativeHandleAccessBeginV1(xrtValueObjectGet(byHost ? resolver : addresses, key),
            policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &endpoint)) {
        if (xl6ExecutionResourceEnterV1(e.raw, true, &scope)) {
            if (!byHost || xl6ExecutionResourceEnterV1(endpoint.raw, true, &dns)) {
                ok = sample(scope.engine, dns.resolver, byHost ? NULL : endpoint.raw, port, count, byHost, output);
                if (byHost) xl6ExecutionResourceLeaveV1(&dns);
            }
            xl6ExecutionResourceLeaveV1(&scope);
        }
        ok = xl6NativeHandleAccessEndV1(&endpoint) && ok;
    }
    return xl6NativeHandleAccessEndV1(&e) && ok;
}
