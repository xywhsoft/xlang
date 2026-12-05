#include "tcp_server_reference.h"
#include <string.h>

static xnetengine* engine;
static xmqttserver* server;
static xnetlistener* listener;
static xatomic32 ingressRefs;
static xtlsserverconfig tls;
static xatomic32 authReleased;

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

static uint16 start(const xnetlistenereventsownershipv1* policy, const xmqttserverauthconfig* auth)
{
    xmqttserverconfig config;
    if (!xmqttServerConfigInit(&config)) return 0;
    config.Authorize = allow;
    bool created = auth ? xmqttServerCreateAuthRequired(engine, &config, auth, &server) :
        xmqttServerCreate(engine, &config, &server);
    if (!created) return 0;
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
    return start(&policy, NULL);
}

uint16 xmqttBenchServerStartTls(xtlsidentity* identity)
{
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = acceptTls}, drop, &ops};
    xrtTlsServerConfigInit(&tls);
    tls.Context = xrtTlsContextCreate(NULL);
    if (!tls.Context) return 0;
    tls.Identity = xrtTlsIdentityRetain(identity);
    uint16 port = tls.Identity ? start(&policy, NULL) : 0;
    if (!port) {
        xrtTlsIdentityRelease((xtlsidentity*)tls.Identity);
        xrtTlsContextRelease((xtlscontext*)tls.Context);
        tls = (xtlsserverconfig){0};
    }
    return port;
}

static int authStage;

static bool sameBytes(xbytesview bytes, const char* expected, size_t size)
{
    return bytes.Data && bytes.Size == size && !memcmp(bytes.Data, expected, size);
}

static xmqttserverauthdecision benchAuth(const xmqttserverauthrequest* request, void** exchange, xbytesview* reply, void* data)
{
    (void)data;
    if (!sameBytes((xbytesview){(cbytes)request->Method.Data, request->Method.Size}, "bench", 5))
        return XMQTT_SERVER_AUTH_UNSUPPORTED;
    if ((request->Phase == XMQTT_SERVER_AUTH_CONNECT && sameBytes(request->Data, "hello", 5)) ||
        (request->Phase == XMQTT_SERVER_AUTH_REAUTHENTICATE && sameBytes(request->Data, "refresh", 7))) {
        *exchange = &authStage;
        *reply = (xbytesview){(cbytes)"challenge", 9};
        return XMQTT_SERVER_AUTH_CHALLENGE;
    }
    if (request->Phase == XMQTT_SERVER_AUTH_CONTINUE && *exchange == &authStage &&
        sameBytes(request->Data, "answer", 6)) {
        *reply = (xbytesview){(cbytes)"done", 4};
        return XMQTT_SERVER_AUTH_ACCEPT;
    }
    return XMQTT_SERVER_AUTH_DENY;
}

static void benchAuthRelease(void* exchange, void* data)
{
    (void)data;
    if (exchange == &authStage) xrtAtomic32FetchAdd(&authReleased, 1, XMEMORY_RELEASE);
}

uint16 xmqttBenchServerStartAuth(void)
{
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = accept}, drop, &ops};
    xmqttserverauthconfig auth;
    if (!xmqttServerAuthConfigInit(&auth)) return 0;
    auth.Step = benchAuth;
    auth.Release = benchAuthRelease;
    xrtAtomic32Init(&authReleased, 0);
    return start(&policy, &auth);
}

int xmqttBenchServerAuthReleased(void)
{
    return xrtAtomic32Load(&authReleased, XMEMORY_ACQUIRE);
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
