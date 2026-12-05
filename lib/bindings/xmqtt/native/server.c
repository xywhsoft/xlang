#include "xlang_xmqtt_server.h"
#include "xmqtt_reconnect_internal.h"
#include "xmqtt_worker_internal.h"

typedef struct ServerListener {
    struct ServerListener* next;
    XL6XmqttServer* owner;
    xnetlistener* native;
    xatomic32 owners;
} ServerListener;

struct XL6XmqttServer {
    bool active;
    xmqttserver* native;
    xnetengine* engine;
    size_t maxPacket;
    xatomic32 stopping;
    xatomicptr listeners;
    XL6XmqttServerAuthorize authorize;
    XL6XmqttServerAuthorizeTopic authorizeTopic;
    void* connectData;
    void* topicData;
    XL6XmqttClientCallbackOwner connectOwner, topicOwner;
};

struct XL6XmqttServerConnect {
    XL6XmqttServer* server;
    const xmqttconnectpacket* packet;
};

struct XL6XmqttServerTopic {
    XL6XmqttServer* server;
    xstrview clientId, topic;
    bool publishing;
};

static bool serverError(xerrkind kind, cstr detail)
{
    xrtSetErrorInfo(kind, "xlang.xmqtt.server", 1, detail);
    return false;
}

int xl6XmqttServerDefaults(XL6XmqttServerConfig* output)
{
    xmqttserverconfig c;
    if (!xmqttServerConfigInit(&c)) return 0;
    *output = (XL6XmqttServerConfig){c.Size, c.MaxConnections, c.MaxClientIdBytes, c.MaxPersistentSessions,
        c.MaxSubscriptions, c.MaxSubscriptionsPerConnection, c.MaxSubscribersPerTopic, c.MaxTopicBytes,
        c.MaxWildcardNodes, c.MaxRetainedTopics, c.MaxRetainedBytes, c.MaxOutgoingPublishes,
        c.MaxOutgoingPublishesPerConnection, c.MaxOutgoingPublishBytes, c.MaxIncomingPublishes,
        c.ReceiveMaximum, c.ConnectTimeout, c.Codec, c.Allow311, c.MaxWillBytes};
    return 1;
}

int xl6XmqttServerListenDefaults(XL6XmqttServerListenConfig* output)
{
    xnetlistenconfig c;
    xrtNetListenConfigInit(&c);
    *output = (XL6XmqttServerListenConfig){c.Stream, c.Affinity, c.AcceptConcurrency, c.AcceptQueueLimit,
        c.Backlog, c.Distribution, c.ReuseAddress, c.ReusePort, c.ExclusiveAddress, c.IPv6Only};
    return 1;
}

static xmqttserverpermission authorizeConnect(xmqttversion version, const xmqttconnectpacket* packet, void* raw)
{
    XL6XmqttServer* server = raw;
    XL6XmqttServerConnect view = {server, packet};
    return server->authorize(version, &view, server->connectData);
}

static xmqttserverpermission authorizeTopic(xmqttversion version, xstrview clientId, xstrview topic,
    bool publishing, void* raw)
{
    XL6XmqttServer* server = raw;
    XL6XmqttServerTopic view = {server, clientId, topic, publishing};
    return server->authorizeTopic(version, &view, server->topicData);
}

static void dropAuthorizers(XL6XmqttServer* server)
{
    xl6XmqttDropCallback(&server->topicOwner);
    xl6XmqttDropCallback(&server->connectOwner);
    server->authorize = NULL;
    server->authorizeTopic = NULL;
    server->connectData = NULL;
    server->topicData = NULL;
}

int xl6XmqttServerAllocate(XL6XmqttServer** output)
{
    XL6XmqttServer* server = xrtCalloc(1, sizeof(*server));
    if (!server) return -1;
    xrtAtomic32Init(&server->stopping, 0);
    xrtAtomicPtrInit(&server->listeners, NULL);
    *output = server;
    return 0;
}

void xl6XmqttServerRollback(XL6XmqttServer* server) { xrtFree(server); }

bool xl6XmqttServerStart(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* c,
    XL6XmqttServerAuthorize connect, void* connectData, const XL6XmqttClientCallbackOwner* connectOwner,
    XL6XmqttServerAuthorizeTopic topic, void* topicData, const XL6XmqttClientCallbackOwner* topicOwner)
{
    if (server->native) return serverError(XERR_STATE, "MQTT Server is already started");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(engine, xl6NetEngineHandlePolicyV1Get(), &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool created = false;
    if (xl6ExecutionResourceEnterV1(access.raw, true, &scope) && scope.engine) {
        if ((!connect || xl6XmqttHoldCallback(&server->connectOwner, connectOwner)) &&
            (!topic || xl6XmqttHoldCallback(&server->topicOwner, topicOwner))) {
            const xmqttserverconfig native = {
                .Size = c->Size, .MaxConnections = c->MaxConnections, .MaxClientIdBytes = c->MaxClientIdBytes,
                .MaxPersistentSessions = c->MaxPersistentSessions, .MaxSubscriptions = c->MaxSubscriptions,
                .MaxSubscriptionsPerConnection = c->MaxSubscriptionsPerConnection, .MaxSubscribersPerTopic = c->MaxSubscribersPerTopic,
                .MaxTopicBytes = c->MaxTopicBytes, .MaxWildcardNodes = c->MaxWildcardNodes,
                .MaxRetainedTopics = c->MaxRetainedTopics, .MaxRetainedBytes = c->MaxRetainedBytes,
                .MaxOutgoingPublishes = c->MaxOutgoingPublishes, .MaxOutgoingPublishesPerConnection = c->MaxOutgoingPublishesPerConnection,
                .MaxOutgoingPublishBytes = c->MaxOutgoingPublishBytes, .MaxIncomingPublishes = c->MaxIncomingPublishes,
                .ReceiveMaximum = c->ReceiveMaximum, .ConnectTimeout = c->ConnectTimeout, .Codec = c->Codec,
                .Allow311 = c->Allow311, .Authorize = connect ? authorizeConnect : NULL,
                .AuthorizeTopic = topic ? authorizeTopic : NULL, .User = server, .MaxWillBytes = c->MaxWillBytes
            };
            created = xmqttServerCreate(scope.engine, &native, &server->native);
            if (created) {
                server->engine = scope.engine;
                server->maxPacket = c->Codec.MaxPacketBytes;
                server->authorize = connect;
                server->authorizeTopic = topic;
                server->connectData = connectData;
                server->topicData = topicData;
            }
        }
    } else if (scope.resource) serverError(XERR_STATE, "MQTT Server requires a running NetEngine");
    if (scope.resource) xl6ExecutionResourceLeaveV1(&scope);
    if (!created) dropAuthorizers(server);
    bool ended = xl6NativeHandleAccessEndV1(&access);
    return created && ended;
}

static bool acceptTcp(xnetlistener* native, xnetstream* stream, void* data)
{
    (void)native;
    ServerListener* listener = data;
    return xmqttServerAttach(listener->owner->native, stream);
}

static void dropListenerContext(const void* raw)
{
    ServerListener* listener = (void*)raw;
    xrtAtomic32FetchSub(&listener->owners, 1, XMEMORY_RELEASE);
}

static bool countListenerContext(const void* raw, size_t* count)
{
    const ServerListener* listener = raw;
    *count = xrtAtomic32Load(&listener->owners, XMEMORY_ACQUIRE);
    return true;
}

static bool traceListenerContext(const void* raw, xrtownershipvisitor visit, void* context)
{
    (void)raw;
    (void)visit;
    (void)context;
    return true;
}

static const xrtownershipops listenerOps = {countListenerContext, traceListenerContext};
static const xnetlistenereventsownershipv1 tcpAcceptPolicy = {sizeof(tcpAcceptPolicy), {.Accept = acceptTcp},
    dropListenerContext, &listenerOps};

static bool hasServer(const XL6XmqttServer* server)
{
    return server->native || serverError(XERR_STATE, "MQTT Server is not started");
}

int xl6XmqttServerListenTcp(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c, uint16* port)
{
    if (!hasServer(server)) return 0;
    if (xrtAtomic32Load(&server->stopping, XMEMORY_ACQUIRE))
        return serverError(XERR_STATE, "MQTT Server is already stopped");
    if (c->Stream.ReadLimit < server->maxPacket)
        return serverError(XERR_RANGE, "MQTT listener ReadLimit must cover Codec.MaxPacketBytes");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(address, xl6NetAddressHandlePolicyV1Get(), &access)) return 0;
    const xnetlistenconfig native = {.Address = *(const xnetaddr*)access.raw, .Stream = c->Stream, .Affinity = c->Affinity,
        .AcceptConcurrency = c->AcceptConcurrency, .AcceptQueueLimit = c->AcceptQueueLimit, .Backlog = c->Backlog,
        .Distribution = c->Distribution, .ReuseAddress = c->ReuseAddress, .ReusePort = c->ReusePort,
        .ExclusiveAddress = c->ExclusiveAddress, .IPv6Only = c->IPv6Only};
    if (!xl6NativeHandleAccessEndV1(&access)) return 0;

    ServerListener* listener = xrtCalloc(1, sizeof(*listener));
    if (!listener) return 0;
    listener->owner = server;
    xrtAtomic32Init(&listener->owners, 2);
    listener->native = xrtNetListenOwnedV1(server->engine, &native, listener, &tcpAcceptPolicy);
    if (!listener->native) {
        xrtFree(listener);
        return 0;
    }
    /* Publish before testing stop again: an early policy callback can already have stopped the server. */
    listener->next = xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE);
    xrtAtomicPtrStore(&server->listeners, listener, XMEMORY_SEQ_CST);
    xnetaddr bound;
    if (!xrtNetListenerLocal(listener->native, &bound)) {
        xerror* error = xrtTakeError();
        (void)xrtNetListenerClose(listener->native);
        if (error) xrtSetErrorTake(error);
        return 0;
    }
    if (xrtAtomic32Load(&server->stopping, XMEMORY_SEQ_CST) && !xrtNetListenerClose(listener->native)) return 0;
    *port = bound.Port;
    return 1;
}

int xl6XmqttServerInfo(XL6XmqttServer* server, xmqttserverinfo* info)
{
    return hasServer(server) && xmqttServerInfo(server->native, info);
}

bool xl6XmqttServerStop(XL6XmqttServer* server)
{
    if (!hasServer(server)) return false;
    xrtAtomic32Store(&server->stopping, 1, XMEMORY_SEQ_CST);
    bool ok = xmqttServerClose(server->native);
    for (ServerListener* listener = xrtAtomicPtrLoad(&server->listeners, XMEMORY_SEQ_CST); listener; listener = listener->next)
        if (!xrtNetListenerClose(listener->native)) ok = false;
    return ok;
}

static bool listenerRetired(const ServerListener* listener)
{
    if (xrtAtomic32Load(&listener->owners, XMEMORY_ACQUIRE) != 1) return false;
    /* Count one under Freeze proves that the native Drop callback and the runtime/accept tail are gone. */
    xrtownershipscope freeze = {0};
    if (!xrtOwnershipFreezeTryBegin(&freeze)) return false;
    const xrtownershipref ref = xrtNetListenerOwnership(listener->native);
    size_t count = 0;
    bool retired = ref.Data && ref.Ops->Count(ref.Data, &count) && count == 1;
    return xrtOwnershipScopeEnd(&freeze) && retired;
}

xwaitresult xl6XmqttServerWaitFor(XL6XmqttServer* server, int64 timeout)
{
    if (!hasServer(server)) return XWAIT_ERROR;
    if (timeout < XRT_WAIT_FOREVER) {
        serverError(XERR_ARGUMENT, "invalid MQTT Server wait timeout");
        return XWAIT_ERROR;
    }
    if (xrtNetEngineCurrent(server->engine) || !xrtAtomic32Load(&server->stopping, XMEMORY_ACQUIRE)) {
        serverError(XERR_STATE, "stop MQTT Server before joining, outside Engine workers");
        return XWAIT_ERROR;
    }
    double deadline = __xrtWaitAfter(timeout);
    for (ServerListener* listener = xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE); listener; listener = listener->next) {
        while (!listenerRetired(listener)) {
            int64 remaining = __xrtWaitRemaining(deadline);
            if (remaining < XRT_WAIT_FOREVER) return XWAIT_ERROR;
            if (!remaining) return XWAIT_TIMEOUT;
            xrtSleep(1);
        }
    }
    int64 remaining = __xrtWaitRemaining(deadline);
    return remaining < XRT_WAIT_FOREVER ? XWAIT_ERROR : xmqttServerWaitFor(server->native, remaining);
}

static bool destroyServer(void* raw)
{
    XL6XmqttServer* server = raw;
    if (server->native) {
        if (xrtNetEngineCurrent(server->engine)) return serverError(XERR_STATE, "cannot destroy MQTT Server on an Engine worker");
        if (!xl6XmqttServerStop(server) || xl6XmqttServerWaitFor(server, XRT_WAIT_FOREVER) != XWAIT_OK ||
            !xmqttServerDestroy(server->native)) return false;
        server->native = NULL;
    }
    ServerListener* listener = xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE);
    while (listener) {
        ServerListener* next = listener->next;
        xrtNetListenerDestroy(listener->native);
        xrtFree(listener);
        listener = next;
    }
    dropAuthorizers(server);
    xl6XmqttServerRollback(server);
    return true;
}

static bool traceServer(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttServer* server = raw;
    return !server->native && !xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE) &&
        !server->connectOwner.reference.Data && !server->topicOwner.reference.Data;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttServerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.server", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .Destroy = destroyServer, .TraceRaw = traceServer,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
        XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

static xbytesview bytesFromText(xstrview text) { return (xbytesview){(cbytes)text.Data, text.Size}; }

int xl6XmqttServerConnectFields(const XL6XmqttServerConnect* view, XL6XmqttConnectOptions* output)
{
    const xmqttconnectpacket* c = view->packet;
    *output = (XL6XmqttConnectOptions){c->CleanStart, c->KeepAlive, c->HasWill, c->WillRetain,
        c->WillQos, c->HasUsername, c->HasPassword};
    return 1;
}

xbytesview xl6XmqttServerConnectClientId(const XL6XmqttServerConnect* view) { return bytesFromText(view->packet->ClientId); }
xbytesview xl6XmqttServerConnectUsername(const XL6XmqttServerConnect* view) { return bytesFromText(view->packet->Username); }
xbytesview xl6XmqttServerConnectPassword(const XL6XmqttServerConnect* view) { return view->packet->Password; }
xbytesview xl6XmqttServerConnectWillTopic(const XL6XmqttServerConnect* view) { return bytesFromText(view->packet->WillTopic); }
xbytesview xl6XmqttServerConnectWillPayload(const XL6XmqttServerConnect* view) { return view->packet->WillPayload; }
size_t xl6XmqttServerConnectWillPropertyCount(const XL6XmqttServerConnect* view) { return view->packet->WillProperties.Count; }

static const xmqttproperty* willProperty(const XL6XmqttServerConnect* view, size_t index)
{
    const xmqttpropertylist list = view->packet->WillProperties;
    if (index < list.Count) return &list.Data[index];
    xrtSetErrorKind(XERR_RANGE);
    return NULL;
}

int xl6XmqttServerConnectWillProperty(const XL6XmqttServerConnect* view, size_t index, XL6XmqttProperty* output)
{
    const xmqttproperty* property = willProperty(view, index);
    if (!property) return 0;
    xl6XmqttProjectProperty(property, (xbytesview){0}, output);
    return 1;
}

xbytesview xl6XmqttServerConnectWillPropertyFirst(const XL6XmqttServerConnect* view, size_t index)
{
    const xmqttproperty* property = willProperty(view, index);
    return property ? xl6XmqttPropertyField(property, false) : (xbytesview){0};
}

xbytesview xl6XmqttServerConnectWillPropertySecond(const XL6XmqttServerConnect* view, size_t index)
{
    const xmqttproperty* property = willProperty(view, index);
    return property ? xl6XmqttPropertyField(property, true) : (xbytesview){0};
}

int xl6XmqttServerConnectInfo(const XL6XmqttServerConnect* view, xmqttserverinfo* info) { return xl6XmqttServerInfo(view->server, info); }
bool xl6XmqttServerConnectStop(const XL6XmqttServerConnect* view) { return xl6XmqttServerStop(view->server); }
xbytesview xl6XmqttServerTopicClientId(const XL6XmqttServerTopic* view) { return bytesFromText(view->clientId); }
xbytesview xl6XmqttServerTopicName(const XL6XmqttServerTopic* view) { return bytesFromText(view->topic); }
bool xl6XmqttServerTopicPublishing(const XL6XmqttServerTopic* view) { return view->publishing; }
int xl6XmqttServerTopicInfo(const XL6XmqttServerTopic* view, xmqttserverinfo* info) { return xl6XmqttServerInfo(view->server, info); }
bool xl6XmqttServerTopicStop(const XL6XmqttServerTopic* view) { return xl6XmqttServerStop(view->server); }
