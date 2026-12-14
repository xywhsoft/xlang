#include "tls_reference.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <xl_foreign_net.h>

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

typedef struct TlsSample {
    xnetresolver* resolver;
    xnetaddrlist* addresses;
    const xtlsidentity* identity;
    uint16 port;
    size_t count;
    RedisSample* output;
} TlsSample;

static bool sample(xnetengine* engine, const xtlsclientconfig* session, void* data)
{
    TlsSample* input = data;
    RedisSample* output = input->output;
    xredisclienttlsconfig policy;
    if (!session || !xredisClientTlsConfigInit(&policy)) return false;
    policy.Dial.Family = XNET_FAMILY_IPV4;
    policy.Session = *session;
    if (!input->resolver) policy.Session.ServerName = XRT_STR_LITERAL("localhost");
    xtlsclientauthconfigv1 auth;
    xrtTlsClientAuthConfigInitV1(&auth);
    auth.Identity = input->identity;
    auth.RequireCertificate = false;
    RedisSample before;
    xredisSampleHeap(&before);
    double start = xrtTimer();
    bool ok = true;
    for (size_t i = 0; i < input->count && ok; ++i) {
        xredisclient* client = NULL;
        if (input->resolver)
            ok = xredisClientTlsDial(engine, input->resolver, XRT_STR_LITERAL("localhost"), input->port,
                                      0, NULL, NULL, &policy, &client);
        else if (input->identity)
            ok = xredisClientTlsAuthDialAddressesV1(engine, input->addresses, 0, NULL, NULL, &policy, &auth, &client);
        else
            ok = xredisClientTlsDialAddresses(engine, input->addresses, 0, NULL, NULL, &policy, &client);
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

/* The C comparison borrows every fixture once, outside both measurements. */
int xredisSampleTls(xvalue* engine, xvalue* resolver, xvalue* addresses, xvalue* context, xvalue* identity,
                    uint16 port, size_t count, bool byHost, bool authenticated, RedisSample* output)
{
    XL6_NativeHandleAccessV1 endpoint = {0}, signer = {0};
    XL6_ExecutionScopeV1 dns = {0};
    const xstrview key = XRT_STR_LITERAL("handle");
    const XL6_NativeHandlePolicyV1* policy = byHost ? xl6NetResolverHandlePolicyV1Get()
                                                   : xl6NetAddressListHandlePolicyV1Get();
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(byHost ? resolver : addresses, key),
            policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &endpoint)) return 0;
    bool ok = false;
    if (!authenticated || xl6NativeHandleAccessBeginV1(xrtValueObjectGet(identity, key),
            xl6TlsIdentityHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &signer)) {
        if (!byHost || xl6ExecutionResourceEnterV1(endpoint.raw, true, &dns)) {
            TlsSample input = {dns.resolver, byHost ? NULL : endpoint.raw, signer.raw, port, count, output};
            ok = xl6ForeignNetClientVisitV1(xrtValueObjectGet(engine, key), xrtValueObjectGet(context, key),
                                          sample, &input);
            if (byHost) xl6ExecutionResourceLeaveV1(&dns);
        }
        if (authenticated) ok = xl6NativeHandleAccessEndV1(&signer) && ok;
    }
    return xl6NativeHandleAccessEndV1(&endpoint) && ok;
}
