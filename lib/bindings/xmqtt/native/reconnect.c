#include "xmqtt_reconnect_internal.h"
#include "xmqtt_session_internal.h"
#include "xmqtt_store_writer_internal.h"
#include "xmqtt_worker_internal.h"

struct XL6XmqttReconnect {
    bool active;
    xmqttreconnect* native;
    XL6XmqttJournalPool* pool;
    xvalue* engineHandle;
    XL6_ExecutionResourceV1* resolver;
    XL6XmqttReconnectFactory factory;
    void* factoryData;
    XL6XmqttClientCallbackOwner factoryOwner, eventOwner, clientOwner, subscriptionOwner;
    XL6_ForeignView* writerView;
    XL6XmqttStoreWriter* writer;
    XL6XmqttStoreClock clock;
    void* clockData;
    XL6XmqttClientCallbackOwner clockOwner;
};

typedef struct ReconnectStoreStart {
    XL6XmqttSession* session;
    XL6_ForeignView* writer;
    XL6XmqttStoreClock clock;
    void* clockData;
    const XL6XmqttClientCallbackOwner* clockOwner;
} ReconnectStoreStart;

struct XL6XmqttClientLease {
    bool active;
    xmqttclientlease native;
    XL6_ForeignView* controller;
};

bool xl6XmqttReconnectError(cstr detail)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.reconnect", 1, detail);
    return false;
}

int xl6XmqttReconnectDefaults(XL6XmqttReconnectConfig* output)
{
    xmqttreconnectconfig native;
    if (!xmqttReconnectConfigInit(&native)) return 0;
    *output = (XL6XmqttReconnectConfig){
        .Size = native.Size, .MaxControlBytes = native.MaxControlBytes, .MaxLeases = native.MaxLeases,
        .MaxSessionOutgoing = native.MaxSessionOutgoing, .MaxSessionIncoming = native.MaxSessionIncoming,
        .MaxSessionBytes = native.MaxSessionBytes, .MaxAssignedIdBytes = native.MaxAssignedIdBytes,
        .InitialDelay = native.InitialDelay, .MaxDelay = native.MaxDelay, .StableReset = native.StableReset,
        .RecoveryTimeout = native.RecoveryTimeout, .RetirementPoll = native.RetirementPoll,
        .JitterPermille = native.JitterPermille, .MaxAttempts = native.MaxAttempts, .RetryStatuses = native.RetryStatuses,
        .RandomSeed = native.RandomSeed, .CleanStartFirstOnly = native.CleanStartFirstOnly
    };
    xl6XmqttProjectClientConfig(&native.Client, &output->Client);
    return 1;
}

static xmqttclientstatus makeAttempt(xnetengine* engine, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttclientstoreconfig* store, const xmqttpacket* packet,
    XL6XmqttReconnect* controller, xmqttclient** result)
{
    /* The controller starts another attempt only after the old Client has died. */
    if (controller->resolver) {
        xl6ExecutionResourceReleaseV1(controller->resolver);
        controller->resolver = NULL;
    }
    XL6XmqttReconnectAttempt attempt = {
        .engine = engine, .engineHandle = controller->engineHandle, .affinity = affinity, .config = config,
        .session = session, .store = store, .packet = packet, .status = XMQTT_STATUS_INITIALIZATION
    };
    controller->factory(&attempt, controller->factoryData);
    controller->resolver = attempt.resolver;
    if (!attempt.client) return attempt.status;
    *result = attempt.client;
    return XMQTT_STATUS_OK;
}

static xmqttclientstatus makeClient(xnetengine* engine, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttpacket* packet, void* context, xmqttclient** result)
{
    return makeAttempt(engine, affinity, config, session, NULL, packet, context, result);
}

static xmqttclientstatus makeStoredClient(xnetengine* engine, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttclientstoreconfig* store, const xmqttpacket* packet, void* context,
    xmqttclient** result)
{
    return makeAttempt(engine, affinity, config, session, store, packet, context, result);
}

static bool readWall(void* raw, uint64* output)
{
    const XL6XmqttReconnect* controller = raw;
    return xl6XmqttCallStoreClock(controller->clock, controller->clockData, output);
}

static bool clearReconnect(XL6XmqttReconnect* controller)
{
    if (controller->resolver) {
        xl6ExecutionResourceReleaseV1(controller->resolver);
        controller->resolver = NULL;
    }
    xl6XmqttDropCallback(&controller->clientOwner);
    xl6XmqttDropCallback(&controller->subscriptionOwner);
    xl6XmqttDropCallback(&controller->eventOwner);
    xl6XmqttDropCallback(&controller->factoryOwner);
    xl6XmqttDropCallback(&controller->clockOwner);
    controller->factory = NULL;
    controller->factoryData = NULL;
    xrtValueRelease(controller->engineHandle);
    controller->engineHandle = NULL;
    if (controller->writer) {
        xl6XmqttStoreWriterReleaseClient(controller->writer);
        controller->writer = NULL;
    }
    if (controller->writerView) {
        XL6_ForeignView* view = controller->writerView;
        controller->writerView = NULL;
        if (!xl6ForeignViewReleaseV1(view)) return false;
    }
    if (controller->pool) {
        if (!xl6XmqttJournalPoolRelease(controller->pool)) return false;
        controller->pool = NULL;
    }
    return true;
}

int xl6XmqttReconnectAllocate(XL6XmqttReconnect** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttReconnectRollback(XL6XmqttReconnect* raw) { xrtFree(raw); }

static bool noLeases(const XL6XmqttReconnect* controller)
{
    if (!controller->native) return true;
    xmqttreconnectinfo info;
    if (!xmqttReconnectInfo(controller->native, &info)) return false;
    return !info.Leases || xl6XmqttReconnectError("release all Client leases before destroying Reconnect");
}

static bool requestReconnectClose(void* raw)
{
    return xl6XmqttCallScopeAllowsClose(raw) && noLeases(raw);
}

static bool destroyReconnect(void* raw)
{
    XL6XmqttReconnect* controller = raw;
    if (controller->native) {
        if (!noLeases(controller)) return false;
        if (!xmqttReconnectDestroy(controller->native)) return false;
        controller->native = NULL;
    }
    if (!clearReconnect(controller)) return false;
    xl6XmqttReconnectRollback(controller);
    return true;
}

static bool traceReconnect(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttReconnect* controller = raw;
    return !controller->native && !controller->engineHandle && !controller->pool && !controller->resolver &&
        !controller->eventOwner.reference.Data && !controller->clientOwner.reference.Data &&
        !controller->factoryOwner.reference.Data && !controller->subscriptionOwner.reference.Data &&
        !controller->writerView && !controller->clockOwner.reference.Data;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttReconnectPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.reconnect", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = requestReconnectClose,
    .Destroy = destroyReconnect, .TraceRaw = traceReconnect,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
        XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

static bool createReconnect(xnetengine* engine, XL6XmqttReconnect* controller, uint64 affinity,
    xmqttreconnectconfig* config, const xmqttpacket* request, const XL6XmqttSubscriptionStart* subscriptions,
    XL6XmqttProperties* properties, XL6XmqttProperties* will)
{
    xtaskpool* pool = controller->pool->native;
    if (subscriptions) return xl6XmqttCreateSubscribed(engine, pool, affinity, config, request, subscriptions,
        properties, will, &controller->native);
    return xmqttReconnectCreate(engine, pool, affinity, config, request, &controller->native);
}

static bool createDurable(xnetengine* engine, XL6XmqttReconnect* controller, uint64 affinity,
    xmqttreconnectconfig* config, const xmqttpacket* request, const ReconnectStoreStart* start,
    const XL6XmqttSubscriptionStart* subscriptions, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    bool* ended)
{
    XL6_ForeignViewCallV1 call = {0};
    XL6XmqttCallScope storage;
    if (!xl6ForeignViewCallBeginV1(start->writer, &call, &storage, sizeof(storage))) return false;
    controller->writerView = xl6ForeignViewRetainV1(start->writer);
    xmqttstorewrite* writer = controller->writerView ? xl6XmqttStoreWriterClaimClient(call.raw) : NULL;
    bool created = false;
    if (writer) {
        controller->writer = call.raw;
        xmqttsession* session = xl6XmqttSessionTransferBegin(start->session);
        if (session) {
            const xmqttclientstoreconfig store = {sizeof(store), writer, readWall, controller};
            const xmqttreconnectstoreplan plan = {session, &store, makeStoredClient};
            config->Store = &plan;
            config->Factory = NULL;
            created = createReconnect(engine, controller, affinity, config, request, subscriptions, properties, will);
            config->Store = NULL;
            xl6XmqttSessionTransferFinish(start->session, created);
        }
    }
    *ended = xl6ForeignViewCallEndV1(&call);
    return created;
}

static bool startReconnect(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    uint64 affinity, const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet,
    XL6XmqttReconnectFactory factory, void* factoryData, const XL6XmqttClientCallbackOwner* factoryOwner,
    XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttreconnectnotify notify, void* notifyData, const XL6XmqttClientCallbackOwner* notifyOwner,
    xmqttclientnotify receive, void* receiveData, const XL6XmqttClientCallbackOwner* receiveOwner,
    const XL6XmqttSubscriptionStart* subscriptions, const ReconnectStoreStart* store)
{
    if (controller->native || controller->pool || !pool->native || !factory)
        return xl6XmqttReconnectError("Reconnect.start requires an empty controller and a running cleanup pool");
    if (store && !store->clock) return xl6XmqttReconnectError("durable Reconnect requires a clock");
    if (pool->refs == SIZE_MAX) return xl6XmqttReconnectError("Reconnect cleanup pool reference limit");
    XL6_NativeHandleAccessV1 handle = {0};
    if (!xl6XmqttBorrowNetHandle(engine, xl6NetEngineHandlePolicyV1Get(), &handle)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool created = false;
    bool storeScopeEnded = true;
    if (xl6ExecutionResourceEnterV1(handle.raw, true, &scope) && scope.engine) {
        const xstrview key = XRT_STR_LITERAL("handle");
        controller->engineHandle = xrtValueRetain(xrtValueObjectGet(engine, key));
        if (controller->engineHandle && xl6XmqttHoldCallback(&controller->factoryOwner, factoryOwner) &&
            (!notify || xl6XmqttHoldCallback(&controller->eventOwner, notifyOwner)) &&
            (!receive || xl6XmqttHoldCallback(&controller->clientOwner, receiveOwner)) &&
            (!subscriptions || !subscriptions->notify ||
                xl6XmqttHoldCallback(&controller->subscriptionOwner, subscriptions->owner)) &&
            (!store || xl6XmqttHoldCallback(&controller->clockOwner, store->clockOwner))) {
            xmqttreconnectconfig native = {
                .Size = config->Size, .MaxControlBytes = config->MaxControlBytes, .MaxLeases = config->MaxLeases,
                .MaxSessionOutgoing = config->MaxSessionOutgoing, .MaxSessionIncoming = config->MaxSessionIncoming,
                .MaxSessionBytes = config->MaxSessionBytes, .MaxAssignedIdBytes = config->MaxAssignedIdBytes,
                .InitialDelay = config->InitialDelay, .MaxDelay = config->MaxDelay, .StableReset = config->StableReset,
                .RecoveryTimeout = config->RecoveryTimeout, .RetirementPoll = config->RetirementPoll,
                .JitterPermille = config->JitterPermille, .MaxAttempts = config->MaxAttempts,
                .RetryStatuses = config->RetryStatuses, .RandomSeed = config->RandomSeed,
                .CleanStartFirstOnly = config->CleanStartFirstOnly, .Factory = makeClient, .FactoryData = controller,
                .Notify = notify, .User = notifyData
            };
            xl6XmqttApplyClientConfig(&native.Client, &config->Client);
            native.Client.Notify = receive;
            native.Client.User = receiveData;
            XL6XmqttPacketLoan loan;
            XL6XmqttPropertyLoans propertyLoans = {0};
            if (xl6XmqttPacketBorrowDescriptor(packet, &loan)) {
                xmqttpacket prepared;
                const xmqttpacket* request = xl6XmqttWithProperties(loan.descriptor, properties, will, &propertyLoans,
                    &prepared);
                if (request) {
                    ++pool->refs;
                    controller->pool = pool;
                    controller->factory = factory;
                    controller->factoryData = factoryData;
                    if (store) {
                        controller->clock = store->clock;
                        controller->clockData = store->clockData;
                        created = createDurable(scope.engine, controller, affinity, &native, request, store,
                            subscriptions, properties, will, &storeScopeEnded);
                    } else created = createReconnect(scope.engine, controller, affinity, &native, request,
                        subscriptions, properties, will);
                }
                xl6XmqttEndPropertyLoans(&propertyLoans);
                xl6XmqttPacketEndDescriptor(packet);
            }
        }
    } else if (scope.resource) {
        xl6XmqttReconnectError("Reconnect needs a running NetEngine");
    }
    if (scope.resource) xl6ExecutionResourceLeaveV1(&scope);
    if (!created) {
        xerror* cause = xrtTakeError();
        (void)clearReconnect(controller);
        if (cause) xrtSetErrorTake(cause);
    }
    bool ended = xl6NativeHandleAccessEndV1(&handle);
    return created && ended && storeScopeEnded;
}

bool xl6XmqttReconnectStart(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    uint64 affinity, const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet,
    XL6XmqttReconnectFactory factory, void* factoryData, const XL6XmqttClientCallbackOwner* factoryOwner,
    XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttreconnectnotify notify, void* notifyData, const XL6XmqttClientCallbackOwner* notifyOwner,
    xmqttclientnotify receive, void* receiveData, const XL6XmqttClientCallbackOwner* receiveOwner)
{
    return startReconnect(controller, engine, pool, affinity, config, packet, factory, factoryData, factoryOwner,
        properties, will, notify, notifyData, notifyOwner, receive, receiveData, receiveOwner, NULL, NULL);
}

bool xl6XmqttReconnectStartSubscribed(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    uint64 affinity, const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet,
    const XL6XmqttSubscriptionsConfig* subscriptions, const XL6XmqttInitialSubscription* initial, size_t count,
    XL6XmqttReconnectFactory factory, void* factoryData, const XL6XmqttClientCallbackOwner* factoryOwner,
    xmqttsubscriptionsnotify onResult, void* resultData, const XL6XmqttClientCallbackOwner* resultOwner,
    XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttreconnectnotify notify, void* notifyData, const XL6XmqttClientCallbackOwner* notifyOwner,
    xmqttclientnotify receive, void* receiveData, const XL6XmqttClientCallbackOwner* receiveOwner)
{
    const XL6XmqttSubscriptionStart start = {subscriptions, initial, count, onResult, resultData, resultOwner};
    return startReconnect(controller, engine, pool, affinity, config, packet, factory, factoryData, factoryOwner,
        properties, will, notify, notifyData, notifyOwner, receive, receiveData, receiveOwner, &start, NULL);
}

bool xl6XmqttReconnectStartStore(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    uint64 affinity, const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet, XL6XmqttSession* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttReconnectFactory factory, void* factoryData, const XL6XmqttClientCallbackOwner* factoryOwner,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttreconnectnotify notify, void* notifyData,
    const XL6XmqttClientCallbackOwner* notifyOwner, xmqttclientnotify receive, void* receiveData,
    const XL6XmqttClientCallbackOwner* receiveOwner)
{
    const ReconnectStoreStart store = {session, writer, clock, clockData, clockOwner};
    return startReconnect(controller, engine, pool, affinity, config, packet, factory, factoryData, factoryOwner,
        properties, will, notify, notifyData, notifyOwner, receive, receiveData, receiveOwner, NULL, &store);
}

bool xl6XmqttReconnectStartStoreSubscribed(XL6XmqttReconnect* controller, xvalue* engine, XL6XmqttJournalPool* pool,
    uint64 affinity, const XL6XmqttReconnectConfig* config, XL6XmqttPacket* packet, XL6XmqttSession* session,
    XL6_ForeignView* writer, const XL6XmqttSubscriptionsConfig* subscriptions,
    const XL6XmqttInitialSubscription* initial, size_t count, XL6XmqttStoreClock clock, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttReconnectFactory factory, void* factoryData,
    const XL6XmqttClientCallbackOwner* factoryOwner, xmqttsubscriptionsnotify onResult, void* resultData,
    const XL6XmqttClientCallbackOwner* resultOwner, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttreconnectnotify notify, void* notifyData, const XL6XmqttClientCallbackOwner* notifyOwner,
    xmqttclientnotify receive, void* receiveData, const XL6XmqttClientCallbackOwner* receiveOwner)
{
    const ReconnectStoreStart store = {session, writer, clock, clockData, clockOwner};
    const XL6XmqttSubscriptionStart start = {subscriptions, initial, count, onResult, resultData, resultOwner};
    return startReconnect(controller, engine, pool, affinity, config, packet, factory, factoryData, factoryOwner,
        properties, will, notify, notifyData, notifyOwner, receive, receiveData, receiveOwner, &start, &store);
}

static bool hasController(const XL6XmqttReconnect* controller)
{
    return controller->native || xl6XmqttReconnectError("Reconnect is not started");
}

int xl6XmqttReconnectInfo(XL6XmqttReconnect* controller, xmqttreconnectinfo* info)
{
    return hasController(controller) && xmqttReconnectInfo(controller->native, info);
}

int xl6XmqttReconnectEventInfo(xmqttreconnect* controller, xmqttreconnectinfo* info)
{
    return xmqttReconnectInfo(controller, info);
}

int xl6XmqttReconnectSubscriptionsInfo(XL6XmqttReconnect* controller, xmqttsubscriptionsinfo* info)
{
    return hasController(controller) && xmqttReconnectSubscriptionsInfo(controller->native, info);
}

int xl6XmqttReconnectSubscriptionInfo(XL6XmqttReconnect* controller, xstrview filter, xmqttsubscriptionintentinfo* info)
{
    return hasController(controller) ? xl6XmqttReconnectEventSubscriptionInfo(controller->native, filter, info) : -1;
}

#define XMQTT_RECONNECT_INTENT(Name) \
int xl6XmqttReconnect##Name(XL6XmqttReconnect* controller, XL6XmqttPacket* packet, \
    XL6XmqttProperties* properties, uint64* revision) \
{ \
    return hasController(controller) ? xl6XmqttReconnectEvent##Name(controller->native, packet, properties, revision) : \
        XMQTT_ADMISSION_ERROR; \
}
XMQTT_RECONNECT_INTENT(SubscribeIntent)
XMQTT_RECONNECT_INTENT(UnsubscribeIntent)
#undef XMQTT_RECONNECT_INTENT

bool xl6XmqttReconnectStop(XL6XmqttReconnect* controller)
{
    return hasController(controller) && xmqttReconnectClose(controller->native);
}

xwaitresult xl6XmqttReconnectWaitFor(XL6XmqttReconnect* controller, int64 timeout)
{
    return hasController(controller) ? xmqttReconnectWaitFor(controller->native, timeout) : XWAIT_ERROR;
}

int xl6XmqttReconnectAttemptConfig(XL6XmqttReconnectAttempt* attempt, XL6XmqttClientConfig* output)
{
    xl6XmqttProjectClientConfig(attempt->config, output);
    return 1;
}

xbytesview xl6XmqttReconnectAttemptClientId(const XL6XmqttReconnectAttempt* attempt)
{
    xstrview value = attempt->packet->Body.Connect.ClientId;
    return (xbytesview){(const unsigned char*)value.Data, value.Size};
}

bool xl6XmqttReconnectAttemptCleanStart(const XL6XmqttReconnectAttempt* attempt)
{
    return attempt->packet->Body.Connect.CleanStart;
}

bool xl6XmqttReconnectAttemptDurable(const XL6XmqttReconnectAttempt* attempt)
{
    return attempt->store != NULL;
}

bool xl6XmqttReconnectAttemptReject(XL6XmqttReconnectAttempt* attempt, xmqttclientstatus status)
{
    if (attempt->client || attempt->rejected || status <= XMQTT_STATUS_OK || status > XMQTT_STATUS_AUTHENTICATION)
        return xl6XmqttReconnectError("invalid Reconnect factory refusal");
    attempt->status = status;
    attempt->rejected = true;
    return true;
}

int xl6XmqttClientLeaseAllocate(XL6XmqttClientLease** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttClientLeaseRollback(XL6XmqttClientLease* raw) { xrtFree(raw); }

bool xl6XmqttClientLeaseRelease(XL6XmqttClientLease* lease)
{
    if (!lease->controller) return xl6XmqttReconnectError("Client lease is inactive");
    bool released = xmqttReconnectRelease(&lease->native);
    if (!lease->native.Owner) {
        /* The native lease is already unlinked if the final wake failed. */
        XL6_ForeignView* view = lease->controller;
        lease->controller = NULL;
        if (!xl6ForeignViewReleaseV1(view)) return false;
    }
    return released;
}

static bool destroyLease(void* raw)
{
    XL6XmqttClientLease* lease = raw;
    if (lease->controller && !xl6XmqttClientLeaseRelease(lease)) return false;
    xl6XmqttClientLeaseRollback(lease);
    return true;
}

static bool traceLease(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttClientLease* lease = raw;
    return !lease->controller;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttClientLeasePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.reconnect.lease", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .Destroy = destroyLease, .TraceRaw = traceLease,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
        XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttReconnectAcquire(XL6_ForeignView* controllerView, XL6XmqttClientLease* lease)
{
    if (lease->controller) {
        xl6XmqttReconnectError("Client lease is already active");
        return -1;
    }
    XL6_ForeignViewCallV1 call = {0};
    XL6XmqttCallScope storage;
    if (!xl6ForeignViewCallBeginV1(controllerView, &call, &storage, sizeof(storage))) return -1;
    XL6XmqttReconnect* controller = call.raw;
    int acquired = -1;
    if (hasController(controller)) {
        XL6_ForeignView* retained = xl6ForeignViewRetainV1(controllerView);
        if (retained) {
            xerror* previous = xrtTakeError();
            if (xmqttReconnectAcquire(controller->native, &lease->native)) {
                lease->controller = retained;
                acquired = 1;
            } else {
                acquired = xrtGetError() ? -1 : 0;
                if (!xl6ForeignViewReleaseV1(retained)) acquired = -1;
            }
            if (acquired < 0 && xrtGetError()) xrtErrorFree(previous);
            else if (previous) xrtSetErrorTake(previous);
        }
    }
    if (xl6ForeignViewCallEndV1(&call)) return acquired;
    if (lease->controller) (void)xl6XmqttClientLeaseRelease(lease);
    return -1;
}

static xmqttclient* leaseClient(XL6XmqttClientLease* lease)
{
    if (!lease->native.Client) xl6XmqttReconnectError("Client lease is inactive");
    return lease->native.Client;
}

uint64 xl6XmqttClientLeaseGeneration(const XL6XmqttClientLease* lease) { return lease->native.Generation; }

int xl6XmqttClientLeaseReady(XL6XmqttClientLease* lease, xfuture** output)
{
    xmqttclient* client = leaseClient(lease);
    if (!client) return -1;
    *output = xmqttClientReady(client);
    return *output ? 0 : -1;
}

bool xl6XmqttClientLeaseAbort(XL6XmqttClientLease* lease)
{
    xmqttclient* client = leaseClient(lease);
    return client && xmqttClientClose(client);
}

xwaitresult xl6XmqttClientLeasePollRetired(XL6XmqttClientLease* lease)
{
    xmqttclient* client = leaseClient(lease);
    return client ? xmqttClientPollRetired(client) : XWAIT_ERROR;
}

xwaitresult xl6XmqttClientLeaseWaitFor(XL6XmqttClientLease* lease, int64 timeout)
{
    xmqttclient* client = leaseClient(lease);
    return client ? xmqttClientWaitFor(client, timeout) : XWAIT_ERROR;
}

#define XMQTT_LEASE_READ(Name, Event, Type, Unavailable) \
int xl6XmqttClientLease##Name(XL6XmqttClientLease* lease, Type* output) \
{ \
    xmqttclient* client = leaseClient(lease); \
    return client ? xl6XmqttEvent##Event(client, output) : Unavailable; \
}
XMQTT_LEASE_READ(Info, Info, xmqttclientinfo, 0)
XMQTT_LEASE_READ(Take, Take, const xmqttmessage*, -1)
XMQTT_LEASE_READ(TakeAuth, TakeAuth, xmqttauthticket*, -1)
XMQTT_LEASE_READ(TlsResumeInfo, TlsResumeInfo, xmqttclienttlsresumeinfo, 0)
XMQTT_LEASE_READ(TakeTlsResume, TakeTlsResume, xtlsresume*, -1)
XMQTT_LEASE_READ(WsInfo, WsInfo, xmqttclientwsconnectinfo, 0)
#undef XMQTT_LEASE_READ

#define XMQTT_LEASE_SUBMIT(Name) \
int xl6XmqttClientLease##Name(XL6XmqttClientLease* lease, XL6XmqttPacket* packet, \
    XL6XmqttProperties* properties, XL6XmqttClientResult* result, int64 timeout) \
{ \
    return xl6XmqttClientSubmit(lease->native.Client, xmqttClient##Name, packet, properties, result, timeout); \
}
XMQTT_LEASE_SUBMIT(Publish)
XMQTT_LEASE_SUBMIT(PublishAsync)
XMQTT_LEASE_SUBMIT(Subscribe)
XMQTT_LEASE_SUBMIT(SubscribeAsync)
XMQTT_LEASE_SUBMIT(Unsubscribe)
XMQTT_LEASE_SUBMIT(UnsubscribeAsync)
XMQTT_LEASE_SUBMIT(Disconnect)
XMQTT_LEASE_SUBMIT(DisconnectAsync)
XMQTT_LEASE_SUBMIT(Reauthenticate)
XMQTT_LEASE_SUBMIT(ReauthenticateAsync)
#undef XMQTT_LEASE_SUBMIT
