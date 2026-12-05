#include "tcp_server_reference.h"

static xnetengine* engine;
static xmqttserver* server;
static xnetlistener* listener;
static xatomic32 ingressRefs;
static xtlsserverconfig tls;

static xmqttserverpermission allow(xmqttversion version, const xmqttconnectpacket* packet, void* data)
{
    (void)version; (void)packet; (void)data;
    return XMQTT_SERVER_ALLOW;
}

static bool accept(xnetlistener* input, xnetstream* stream, void* data)
{
    (void)input; (void)data;
    return xmqttServerAttach(server, stream);
}

static bool acceptTls(xnetlistener* input, xnetstream* stream, void* data)
{
    (void)input; (void)data;
    return xmqttServerAttachTls(server, stream, &tls, NULL);
}

static void drop(const void* data)
{
    xrtAtomic32FetchSub((xatomic32*)data, 1, XMEMORY_RELEASE);
}

static bool count(const void* data, size_t* output)
{
    *output = xrtAtomic32Load(data, XMEMORY_ACQUIRE);
    return true;
}

static bool trace(const void* data, xrtownershipvisitor visit, void* context)
{
    (void)data; (void)visit; (void)context;
    return true;
}

bool xmqttBenchServerPrepare(void)
{
    xnetengineconfig net;
    xrtNetEngineConfigInit(&net);
    net.Workers = 2;
    engine = xrtNetEngineCreate(&net);
    return engine && xrtNetEngineStart(engine);
}

static const xrtownershipops ops = {count, trace};

static uint16 start(const xnetlistenereventsownershipv1* policy)
{
    xmqttserverconfig config;
    if (!xmqttServerConfigInit(&config)) return 0;
    config.Authorize = allow;
    if (!xmqttServerCreate(engine, &config, &server)) return 0;
    xnetlistenconfig input;
    xrtNetListenConfigInit(&input);
    if (!xrtNetAddrLoopback(&input.Address, XNET_FAMILY_IPV4, 0)) return 0;
    xrtAtomic32Init(&ingressRefs, 2);
    listener = xrtNetListenOwnedV1(engine, &input, &ingressRefs, policy);
    xnetaddr local;
    return listener && xrtNetListenerLocal(listener, &local) ? local.Port : 0;
}

uint16 xmqttBenchServerStart(void)
{
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = accept}, drop, &ops};
    return start(&policy);
}

uint16 xmqttBenchServerStartTls(xtlsidentity* identity)
{
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = acceptTls}, drop, &ops};
    xrtTlsServerConfigInit(&tls);
    tls.Context = xrtTlsContextCreate(NULL);
    if (!tls.Context) return 0;
    tls.Identity = xrtTlsIdentityRetain(identity);
    uint16 port = tls.Identity ? start(&policy) : 0;
    if (!port) {
        xrtTlsIdentityRelease((xtlsidentity*)tls.Identity);
        xrtTlsContextRelease((xtlscontext*)tls.Context);
        tls = (xtlsserverconfig){0};
    }
    return port;
}

bool xmqttBenchServerInfo(int samples, uint64 forwarded)
{
    for (int i = 0; i < samples; ++i) {
        xmqttserverinfo info;
        if (!xmqttServerInfo(server, &info) || info.Established != 2 || info.Forwarded != forwarded) return false;
    }
    return true;
}

static bool listenerRetired(void)
{
    if (xrtAtomic32Load(&ingressRefs, XMEMORY_ACQUIRE) != 1) return false;
    xrtownershipscope freeze = {0};
    if (!xrtOwnershipFreezeTryBegin(&freeze)) return false;
    const xrtownershipref ref = xrtNetListenerOwnership(listener);
    size_t refs = 0;
    bool retired = ref.Data && ref.Ops->Count(ref.Data, &refs) && refs == 1;
    return xrtOwnershipScopeEnd(&freeze) && retired;
}

bool xmqttBenchServerRetire(void)
{
    if (!xmqttServerClose(server) || !xrtNetListenerClose(listener)) return false;
    double deadline = __xrtWaitAfter(10000);
    while (!listenerRetired()) {
        if (__xrtWaitRemaining(deadline) <= 0) return false;
        xrtSleep(1);
    }
    if (xmqttServerWaitFor(server, __xrtWaitRemaining(deadline)) != XWAIT_OK || !xmqttServerDestroy(server)) return false;
    xrtNetListenerDestroy(listener);
    if (tls.Context) {
        xrtTlsIdentityRelease((xtlsidentity*)tls.Identity);
        xrtTlsContextRelease((xtlscontext*)tls.Context);
        tls = (xtlsserverconfig){0};
    }
    return true;
}

bool xmqttBenchServerStop(void)
{
    return xrtNetEngineDestroy(engine);
}
