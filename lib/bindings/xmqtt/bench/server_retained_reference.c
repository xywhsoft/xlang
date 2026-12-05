#include "server_retained_reference.h"

static xnetengine* engine;
static xmqttserver* broker;
static xnetlistener* listener;
static xatomic32 listenerOwners;
static xatomicptr pending;

static bool accept(xnetlistener* source, xnetstream* stream, void* raw)
{
    (void)source;
    (void)raw;
    return xmqttServerAttach(broker, stream);
}

static void drop(const void* raw)
{
    xrtAtomic32FetchSub((xatomic32*)raw, 1, XMEMORY_RELEASE);
}

static bool count(const void* raw, size_t* output)
{
    *output = xrtAtomic32Load(raw, XMEMORY_ACQUIRE);
    return true;
}

static bool trace(const void* raw, xrtownershipvisitor visitor, void* context)
{
    (void)raw;
    (void)visitor;
    (void)context;
    return true;
}

static bool submit(xmqttserverretainedticket* ticket, xstrview topic,
    const xmqttserverretainedrecord* record, bool remove, double received, void* raw)
{
    (void)topic;
    (void)raw;
    if (record->Version != XMQTT_VERSION_5 || record->RemainingMilliseconds || received <= 0) return false;
    if (!remove) return xmqttServerCompleteRetained(ticket, XMQTT_SERVER_RETAINED_COMMITTED);
    xrtAtomicPtrStore(&pending, ticket, XMEMORY_RELEASE);
    return true;
}

bool xmqttRetainedBenchPrepare(void)
{
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 2;
    xrtAtomicPtrInit(&pending, NULL);
    engine = xrtNetEngineCreate(&options);
    return engine && xrtNetEngineStart(engine);
}

uint16 xmqttRetainedBenchStart(void)
{
    static const xrtownershipops ops = {count, trace};
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = accept}, drop, &ops};
    xmqttserverconfig options;
    if (!xmqttServerConfigInit(&options) || !xmqttServerCreate(engine, &options, &broker) ||
        !xmqttServerSetRetainedCommit(broker, 65536, submit, NULL)) return 0;
    xnetlistenconfig config;
    xrtNetListenConfigInit(&config);
    if (!xrtNetAddrLoopback(&config.Address, XNET_FAMILY_IPV4, 0)) return 0;
    xrtAtomic32Init(&listenerOwners, 2);
    listener = xrtNetListenOwnedV1(engine, &config, &listenerOwners, &policy);
    xnetaddr address;
    return listener && xrtNetListenerLocal(listener, &address) ? address.Port : 0;
}

bool xmqttRetainedBenchPending(void)
{
    return xrtAtomicPtrLoad(&pending, XMEMORY_ACQUIRE) != NULL;
}

bool xmqttRetainedBenchComplete(void)
{
    xmqttserverretainedticket* ticket = xrtAtomicPtrLoad(&pending, XMEMORY_ACQUIRE);
    if (!ticket || !xmqttServerCompleteRetained(ticket, XMQTT_SERVER_RETAINED_COMMITTED)) return false;
    xrtAtomicPtrStore(&pending, NULL, XMEMORY_RELEASE);
    return true;
}

static bool listenerRetired(void)
{
    if (xrtAtomic32Load(&listenerOwners, XMEMORY_ACQUIRE) != 1) return false;
    xrtownershipscope freeze = {0};
    if (!xrtOwnershipFreezeTryBegin(&freeze)) return false;
    const xrtownershipref ref = xrtNetListenerOwnership(listener);
    size_t refs = 0;
    bool retired = ref.Data && ref.Ops->Count(ref.Data, &refs) && refs == 1;
    return xrtOwnershipScopeEnd(&freeze) && retired;
}

bool xmqttRetainedBenchRetire(void)
{
    if (!xmqttServerClose(broker) || !xrtNetListenerClose(listener)) return false;
    double deadline = __xrtWaitAfter(10000);
    while (!listenerRetired()) {
        if (__xrtWaitRemaining(deadline) <= 0) return false;
        xrtSleep(1);
    }
    if (xmqttServerWaitFor(broker, __xrtWaitRemaining(deadline)) != XWAIT_OK || !xmqttServerDestroy(broker)) return false;
    xrtNetListenerDestroy(listener);
    return true;
}

bool xmqttRetainedBenchShutdown(void)
{
    return xrtNetEngineDestroy(engine);
}
