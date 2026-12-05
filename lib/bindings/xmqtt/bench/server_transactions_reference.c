#include <string.h>
#include "server_transactions_reference.h"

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

static bool submit(xmqttserversessionticket* ticket, const xmqttservertransaction* change, void* raw)
{
    (void)raw;
    if (change->Version != XMQTT_VERSION_5 || (!change->Key.High && !change->Key.Low)) return false;
    if (change->Operation == XMQTT_SERVER_SESSION_DISCARD)
        return change->ExpiryInterval == 60 && xmqttServerCompleteSessionCommit(ticket, XMQTT_SERVER_SESSION_COMMITTED);
    if (change->Operation != XMQTT_SERVER_SESSION_UPSERT_SUBSCRIPTIONS || change->Identifier != 1) return false;
    xrtAtomicPtrStore(&pending, ticket, XMEMORY_RELEASE);
    return true;
}

static bool inspectEdit(const xmqttserversessionrecord* row, void* raw)
{
    int* seen = raw;
    if (row->Kind != XMQTT_SERVER_RECORD_SUBSCRIPTION || row->Code != 2 || row->Group.Data) return false;
    xvalue* copy = xrtValueBytes(row->Data);
    xbytesview view;
    bool correct = copy && xrtValueGetBytes(copy, &view) && view.Size == 6 && memcmp(view.Data, "sample", 6) == 0;
    if (copy) xrtValueRelease(copy);
    if (correct) ++*seen;
    return correct;
}

bool xmqttTransactionsBenchVisit(void)
{
    xmqttserversessionticket* ticket = xrtAtomicPtrLoad(&pending, XMEMORY_ACQUIRE);
    int seen = 0;
    return ticket && xmqttServerVisitTransactionSubscriptions(ticket, inspectEdit, &seen) && seen == 1;
}

bool xmqttTransactionsBenchPrepare(void)
{
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 2;
    xrtAtomicPtrInit(&pending, NULL);
    engine = xrtNetEngineCreate(&options);
    return engine && xrtNetEngineStart(engine);
}

uint16 xmqttTransactionsBenchStart(void)
{
    static const xrtownershipops ops = {count, trace};
    static const xnetlistenereventsownershipv1 policy = {sizeof(policy), {.Accept = accept}, drop, &ops};
    xmqttserverconfig options;
    if (!xmqttServerConfigInit(&options) || !xmqttServerCreate(engine, &options, &broker) ||
        !xmqttServerSetSessionTransactions(broker, submit, NULL) || !xmqttServerEnableSubscriptionTransactions(broker)) return 0;
    xnetlistenconfig config;
    xrtNetListenConfigInit(&config);
    if (!xrtNetAddrLoopback(&config.Address, XNET_FAMILY_IPV4, 0)) return 0;
    xrtAtomic32Init(&listenerOwners, 2);
    listener = xrtNetListenOwnedV1(engine, &config, &listenerOwners, &policy);
    xnetaddr address;
    return listener && xrtNetListenerLocal(listener, &address) ? address.Port : 0;
}

bool xmqttTransactionsBenchPending(void)
{
    return xrtAtomicPtrLoad(&pending, XMEMORY_ACQUIRE) != NULL;
}

bool xmqttTransactionsBenchComplete(void)
{
    xmqttserversessionticket* ticket = xrtAtomicPtrLoad(&pending, XMEMORY_ACQUIRE);
    if (!ticket || !xmqttServerCompleteSessionCommit(ticket, XMQTT_SERVER_SESSION_COMMITTED)) return false;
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

bool xmqttTransactionsBenchRetire(void)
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

bool xmqttTransactionsBenchShutdown(void)
{
    return xrtNetEngineDestroy(engine);
}
