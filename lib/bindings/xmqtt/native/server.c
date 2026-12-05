#include "xlang_xmqtt_server.h"
#include "xmqtt_server_transactions_internal.h"
#include "xmqtt_reconnect_internal.h"
#include "xmqtt_worker_internal.h"
#include "xmqtt_tls_server_role.h"
#include <string.h>

typedef struct ServerListener {
    struct ServerListener* next;
    XL6XmqttServer* owner;
    xnetlistener* native;
    xatomic32 owners;
    bool tls;
} ServerListener;

typedef struct ServerTlsListener {
    ServerListener base;
    xvalue* contextOwner;
    xtlsserverconfig config;
    xtlsstreamconfig options;
    bool hasOptions;
} ServerTlsListener;

typedef struct ServerWsListener {
    ServerTlsListener tls;
    xatomic32 pending;
    uint32 maxPending;
    int64 upgradeTimeout;
    xhttp1limits limits;
    xstrview target;
    char targetBytes[];
} ServerWsListener;

typedef struct ServerWsUpgrade {
    ServerWsListener* listener;
    xnetstream* tcp;
    xtlsstream* tls;
    uint64 timer;
    unsigned active;
    bool reading, finished;
} ServerWsUpgrade;

typedef struct ServerAuthHandlers {
    XL6XmqttServerAuthStep step;
    XL6XmqttServerAuthRelease release;
    void* stepData;
    void* releaseData;
    XL6XmqttClientCallbackOwner stepOwner, releaseOwner;
} ServerAuthHandlers;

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
    ServerAuthHandlers auth;
    xatomic32 retainedInstalled;
    XL6XmqttServerRetainedSubmit retainedSubmit;
    void* retainedData;
    XL6XmqttClientCallbackOwner retainedOwner;
    XL6XmqttServerSessionHook sessionHook;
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

struct XL6XmqttServerAuthExchange {
    xvalue* state;
    xvalue* reply;
};

struct XL6XmqttServerAuthRequest {
    const xmqttserverauthrequest* native;
    XL6XmqttServerConnect connect;
    void** exchange;
    xbytesview* reply;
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

int xl6XmqttServerAuthDefaults(XL6XmqttServerAuthConfig* output)
{
    xmqttserverauthconfig c;
    if (!xmqttServerAuthConfigInit(&c)) return 0;
    *output = (XL6XmqttServerAuthConfig){c.Size, c.MaxRounds, c.MaxExchangeBytes, c.ReauthTimeout};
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

static xmqttserverauthdecision authStep(const xmqttserverauthrequest* input, void** exchange, xbytesview* reply, void* raw)
{
    XL6XmqttServer* server = raw;
    XL6XmqttServerAuthExchange* previous = *exchange;
    if (previous && previous->reply) {
        xrtValueRelease(previous->reply);
        previous->reply = NULL;
    }
    XL6XmqttServerAuthRequest request = {input, {server, input->Connect}, exchange, reply};
    return server->auth.step(&request, server->auth.stepData);
}

static void authRelease(void* raw, void* data)
{
    XL6XmqttServerAuthExchange* exchange = raw;
    const XL6XmqttServer* server = data;
    xerror* previous = xrtTakeError();
    if (exchange->state && server->auth.release)
        server->auth.release(exchange, server->auth.releaseData);
    xrtValueRelease(exchange->reply);
    xrtValueRelease(exchange->state);
    xrtFree(exchange);
    if (previous) xrtSetErrorTake(previous);
}

static void dropAuthorizers(XL6XmqttServer* server)
{
    xl6XmqttDropCallback(&server->auth.releaseOwner);
    xl6XmqttDropCallback(&server->auth.stepOwner);
    server->auth = (ServerAuthHandlers){0};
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
    xrtAtomic32Init(&server->retainedInstalled, 0);
    xrtAtomic32Init(&server->sessionHook.installed, 0);
    xrtAtomicPtrInit(&server->listeners, NULL);
    *output = server;
    return 0;
}

void xl6XmqttServerRollback(XL6XmqttServer* server) { xrtFree(server); }

static bool startServer(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* c,
    XL6XmqttServerAuthorize connect, void* connectData, const XL6XmqttClientCallbackOwner* connectOwner,
    XL6XmqttServerAuthorizeTopic topic, void* topicData, const XL6XmqttClientCallbackOwner* topicOwner,
    const XL6XmqttServerAuthConfig* auth, const ServerAuthHandlers* handlers, bool required)
{
    if (server->native) return serverError(XERR_STATE, "MQTT Server is already started");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(engine, xl6NetEngineHandlePolicyV1Get(), &access)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool created = false;
    if (xl6ExecutionResourceEnterV1(access.raw, true, &scope) && scope.engine) {
        if ((!connect || xl6XmqttHoldCallback(&server->connectOwner, connectOwner)) &&
            (!topic || xl6XmqttHoldCallback(&server->topicOwner, topicOwner)) &&
            (!handlers || (xl6XmqttHoldCallback(&server->auth.stepOwner, &handlers->stepOwner) &&
                (!handlers->release || xl6XmqttHoldCallback(&server->auth.releaseOwner, &handlers->releaseOwner))))) {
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
            if (auth) {
                const xmqttserverauthconfig nativeAuth = {auth->Size, auth->MaxRounds, auth->MaxExchangeBytes,
                    auth->ReauthTimeout, authStep, authRelease, server};
                created = required ? xmqttServerCreateAuthRequired(scope.engine, &native, &nativeAuth, &server->native) :
                    xmqttServerCreateAuth(scope.engine, &native, &nativeAuth, &server->native);
            } else {
                created = xmqttServerCreate(scope.engine, &native, &server->native);
            }
            if (created) {
                if (handlers) {
                    server->auth.step = handlers->step;
                    server->auth.stepData = handlers->stepData;
                    server->auth.release = handlers->release;
                    server->auth.releaseData = handlers->releaseData;
                }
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

bool xl6XmqttServerStart(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* config,
    XL6XmqttServerAuthorize connect, void* connectData, const XL6XmqttClientCallbackOwner* connectOwner,
    XL6XmqttServerAuthorizeTopic topic, void* topicData, const XL6XmqttClientCallbackOwner* topicOwner)
{
    return startServer(server, engine, config, connect, connectData, connectOwner, topic, topicData, topicOwner,
        NULL, NULL, false);
}

static bool startAuth(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* config,
    const XL6XmqttServerAuthConfig* auth, XL6XmqttServerAuthStep step, void* stepData,
    const XL6XmqttClientCallbackOwner* stepOwner, XL6XmqttServerAuthRelease release, void* releaseData,
    const XL6XmqttClientCallbackOwner* releaseOwner, XL6XmqttServerAuthorize connect, void* connectData,
    const XL6XmqttClientCallbackOwner* connectOwner, XL6XmqttServerAuthorizeTopic topic, void* topicData,
    const XL6XmqttClientCallbackOwner* topicOwner, bool required)
{
    if (!auth || !step || !stepOwner || (release && !releaseOwner))
        return serverError(XERR_ARGUMENT, "MQTT broker authentication needs a step callback");
    ServerAuthHandlers handlers = {.step = step, .release = release, .stepData = stepData,
        .releaseData = releaseData, .stepOwner = *stepOwner};
    if (release) handlers.releaseOwner = *releaseOwner;
    return startServer(server, engine, config, connect, connectData, connectOwner, topic, topicData, topicOwner,
        auth, &handlers, required);
}

bool xl6XmqttServerStartAuth(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* config,
    const XL6XmqttServerAuthConfig* auth, XL6XmqttServerAuthStep step, void* stepData,
    const XL6XmqttClientCallbackOwner* stepOwner, XL6XmqttServerAuthRelease release, void* releaseData,
    const XL6XmqttClientCallbackOwner* releaseOwner, XL6XmqttServerAuthorize connect, void* connectData,
    const XL6XmqttClientCallbackOwner* connectOwner, XL6XmqttServerAuthorizeTopic topic, void* topicData,
    const XL6XmqttClientCallbackOwner* topicOwner)
{
    return startAuth(server, engine, config, auth, step, stepData, stepOwner, release, releaseData, releaseOwner,
        connect, connectData, connectOwner, topic, topicData, topicOwner, false);
}

bool xl6XmqttServerStartAuthRequired(XL6XmqttServer* server, xvalue* engine, const XL6XmqttServerConfig* config,
    const XL6XmqttServerAuthConfig* auth, XL6XmqttServerAuthStep step, void* stepData,
    const XL6XmqttClientCallbackOwner* stepOwner, XL6XmqttServerAuthRelease release, void* releaseData,
    const XL6XmqttClientCallbackOwner* releaseOwner, XL6XmqttServerAuthorize connect, void* connectData,
    const XL6XmqttClientCallbackOwner* connectOwner, XL6XmqttServerAuthorizeTopic topic, void* topicData,
    const XL6XmqttClientCallbackOwner* topicOwner)
{
    return startAuth(server, engine, config, auth, step, stepData, stepOwner, release, releaseData, releaseOwner,
        connect, connectData, connectOwner, topic, topicData, topicOwner, true);
}

static bool acceptTcp(xnetlistener* native, xnetstream* stream, void* data)
{
    (void)native;
    ServerListener* listener = data;
    return xmqttServerAttach(listener->owner->native, stream);
}

static bool acceptTls(xnetlistener* native, xnetstream* stream, void* data)
{
    (void)native;
    ServerTlsListener* listener = data;
    return xmqttServerAttachTls(listener->base.owner->native, stream, &listener->config,
        listener->hasOptions ? &listener->options : NULL);
}

/* All upgrade events run on the accepted transport's owning Worker. The
 * listener credit covers both its timer and the original transport binding. */
static void leaveUpgrade(ServerWsUpgrade* request)
{
    if (--request->active || request->timer || !request->finished) return;
    ServerWsListener* listener = request->listener;
    xrtFree(request);
    xrtAtomic32FetchSub(&listener->pending, 1, XMEMORY_RELAXED);
    xrtAtomic32FetchSub(&listener->tls.base.owners, 1, XMEMORY_RELEASE);
}

static void finishUpgrade(ServerWsUpgrade* request)
{
    request->finished = true;
    if (request->timer)
        (void)xrtNetEngineTimerCancelCurrent(request->listener->tls.base.owner->engine, request->timer);
}

static void abortUpgrade(ServerWsUpgrade* request)
{
    if (request->finished) return;
    if (request->tls) (void)xrtTlsStreamAbort(request->tls);
    else (void)xrtNetStreamAbort(request->tcp);
}

static void upgradeTimeout(xnetworker* worker, uint64 id, xnetresult result, ptr data)
{
    (void)worker;
    (void)id;
    ServerWsUpgrade* request = data;
    ++request->active;
    request->timer = 0;
    if (result == XNET_RESULT_OK) abortUpgrade(request);
    leaveUpgrade(request);
}

static bool sendUpgradeResponse(ServerWsUpgrade* request, const xwsupgrade* upgrade)
{
    xhttpfield fields[XWS_UPGRADE_RESPONSE_FIELDS_MAX];
    char wire[512];
    size_t count, bytes;
    if (!xrtWsUpgradeResponseFields((xstrview){upgrade->Accept, XWS_ACCEPT_SIZE},
            upgrade->Protocol, (xstrview){0}, fields, XWS_UPGRADE_RESPONSE_FIELDS_MAX, &count) ||
        !xrtHttp1ResponseWrite(XHTTP_VERSION_1_1, XHTTP_STATUS_SWITCHING_PROTOCOLS,
            XRT_STR_LITERAL("Switching Protocols"), fields, count, wire, sizeof(wire), &bytes)) return false;
    if (!request->tls) return xrtNetStreamSend(request->tcp, wire, bytes) == XNET_RESULT_OK;
    size_t written;
    return xrtTlsStreamSend(request->tls, wire, bytes, &written) == XTLS_OK && written == bytes;
}

static void upgradeTransport(ServerWsUpgrade* request, xnetbuf* buffer)
{
    const ServerWsListener* listener = request->listener;
    XL6XmqttServer* server = listener->tls.base.owner;
    if (xrtAtomic32Load(&server->stopping, XMEMORY_ACQUIRE)) {
        abortUpgrade(request);
        return;
    }
    xhttpfield fields[16];
    xhttp1head head;
    xrtHttp1HeadInit(&head, fields, sizeof(fields) / sizeof(fields[0]));
    xhttp1status status = request->tls ? xrtHttp1RequestParseTls(request->tls, &head, &listener->limits, NULL) :
        xrtHttp1RequestParseBuffer(buffer, &head, &listener->limits, NULL);
    if (status == XHTTP1_MORE) return;
    xwsupgradeserverconfig policy;
    xrtWsUpgradeServerConfigInit(&policy);
    policy.Protocols = XRT_STR_LITERAL("mqtt");
    xwsupgrade upgrade;
    xwsstreamconfig config;
    if (status != XHTTP1_READY || head.Target.Size != listener->target.Size ||
        memcmp(head.Target.Data, listener->target.Data, head.Target.Size) ||
        !xrtWsUpgradeRequestCheck(&head, &policy, &upgrade) || !upgrade.Protocol.Size ||
        !xrtWsUpgradeStreamConfig(&config, XWS_ROLE_SERVER, &upgrade)) {
        abortUpgrade(request);
        return;
    }
    if (config.FrameLimit < server->maxPacket) config.FrameLimit = server->maxPacket;
    if (config.MessageLimit < server->maxPacket) config.MessageLimit = server->maxPacket;
    if (!sendUpgradeResponse(request, &upgrade) || request->finished) {
        abortUpgrade(request);
        return;
    }
    /* Pass the still-buffered HTTP prefix so the new binding sees early frames. */
    bool attached = request->tls ? xmqttServerAttachWss(server->native, request->tls, head.Bytes, &config) :
        xmqttServerAttachWs(server->native, request->tcp, head.Bytes, &config);
    if (attached) finishUpgrade(request);
    else abortUpgrade(request);
}

static void readUpgrade(ServerWsUpgrade* request, xnetbuf* buffer)
{
    if (request->finished || request->reading) return;
    ++request->active;
    request->reading = true;
    upgradeTransport(request, buffer);
    request->reading = false;
    leaveUpgrade(request);
}

static void readWsUpgrade(xnetstream* stream, xnetbuf* buffer, ptr data)
{
    (void)stream;
    readUpgrade(data, buffer);
}

static void readWssUpgrade(xtlsstream* stream, const xnetbuf* buffer, ptr data)
{
    (void)stream;
    (void)buffer;
    readUpgrade(data, NULL);
}

static void closedWsUpgrade(xnetstream* stream, xnetresult result, const xerror* error, ptr data)
{
    (void)result;
    (void)error;
    ServerWsUpgrade* request = data;
    ++request->active;
    xrtNetStreamDestroy(stream);
    finishUpgrade(request);
    leaveUpgrade(request);
}

static void closedWssUpgrade(xtlsstream* stream, xnetresult result, const xerror* error, ptr data)
{
    (void)result;
    (void)error;
    ServerWsUpgrade* request = data;
    ++request->active;
    xrtTlsStreamDestroy(stream);
    finishUpgrade(request);
    leaveUpgrade(request);
}

static bool acceptWs(xnetlistener* native, xnetstream* stream, void* data)
{
    (void)native;
    ServerWsListener* listener = data;
    XL6XmqttServer* server = listener->tls.base.owner;
    if (xrtAtomic32Load(&server->stopping, XMEMORY_ACQUIRE)) return false;
    if (xrtAtomic32FetchAdd(&listener->pending, 1, XMEMORY_RELAXED) >= listener->maxPending) {
        xrtAtomic32FetchSub(&listener->pending, 1, XMEMORY_RELAXED);
        return false;
    }
    ServerWsUpgrade* request = xrtCalloc(1, sizeof(*request));
    if (!request) {
        xrtAtomic32FetchSub(&listener->pending, 1, XMEMORY_RELAXED);
        return false;
    }
    xrtAtomic32FetchAdd(&listener->tls.base.owners, 1, XMEMORY_RELAXED);
    request->listener = listener;
    request->tcp = stream;
    request->active = 1;
    request->timer = xrtNetEngineAfter(server->engine, xrtNetWorkerIndex(xrtNetStreamWorker(stream)),
        listener->upgradeTimeout, upgradeTimeout, request);
    static const xnetstreamevents tcpEvents = {.Read = readWsUpgrade, .Close = closedWsUpgrade};
    static const xtlsstreamevents tlsEvents = {.Read = readWssUpgrade, .Close = closedWssUpgrade};
    /* The temporary TLS events must be replaceable by xrtWsStreamAttachTls. */
    bool accepted = request->timer && (listener->tls.base.tls ?
        xrtTlsStreamAccept(stream, &listener->tls.config, listener->tls.hasOptions ? &listener->tls.options : NULL,
            &tlsEvents, request, &request->tls) : xrtNetStreamSetEvents(stream, &tcpEvents, request));
    if (!accepted) finishUpgrade(request);
    leaveUpgrade(request);
    return accepted;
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
    const ServerListener* listener = raw;
    if (!listener->tls) return true;
    const xvalue* owner = ((const ServerTlsListener*)listener)->contextOwner;
    return !owner || visit(xrtValueOwnership(owner), context);
}

static const xrtownershipops listenerOps = {countListenerContext, traceListenerContext};
static const xnetlistenereventsownershipv1 tcpAcceptPolicy = {sizeof(tcpAcceptPolicy), {.Accept = acceptTcp},
    dropListenerContext, &listenerOps};
static const xnetlistenereventsownershipv1 tlsAcceptPolicy = {sizeof(tlsAcceptPolicy), {.Accept = acceptTls},
    dropListenerContext, &listenerOps};
static const xnetlistenereventsownershipv1 wsAcceptPolicy = {sizeof(wsAcceptPolicy), {.Accept = acceptWs},
    dropListenerContext, &listenerOps};

static bool hasServer(const XL6XmqttServer* server)
{
    return server->native || serverError(XERR_STATE, "MQTT Server is not started");
}

static bool prepareListener(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    bool tls, xnetlistenconfig* native)
{
    if (!hasServer(server)) return false;
    if (xrtAtomic32Load(&server->stopping, XMEMORY_ACQUIRE))
        return serverError(XERR_STATE, "MQTT Server is already stopped");
    if (!tls && c->Stream.ReadLimit < server->maxPacket)
        return serverError(XERR_RANGE, "MQTT listener ReadLimit must cover Codec.MaxPacketBytes");
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(address, xl6NetAddressHandlePolicyV1Get(), &access)) return false;
    *native = (xnetlistenconfig){.Address = *(const xnetaddr*)access.raw, .Stream = c->Stream, .Affinity = c->Affinity,
        .AcceptConcurrency = c->AcceptConcurrency, .AcceptQueueLimit = c->AcceptQueueLimit, .Backlog = c->Backlog,
        .Distribution = c->Distribution, .ReuseAddress = c->ReuseAddress, .ReusePort = c->ReusePort,
        .ExclusiveAddress = c->ExclusiveAddress, .IPv6Only = c->IPv6Only};
    return xl6NativeHandleAccessEndV1(&access);
}

static void releaseListener(ServerListener* listener)
{
    if (listener->tls) {
        xvalue* owner = ((ServerTlsListener*)listener)->contextOwner;
        if (owner) {
            xerror* previous = xrtTakeError();
            xrtValueRelease(owner);
            if (previous) xrtSetErrorTake(previous);
        }
    }
    xrtFree(listener);
}

static int bindListener(XL6XmqttServer* server, ServerListener* listener, const xnetlistenconfig* config,
    const xnetlistenereventsownershipv1* policy, uint16* port)
{
    listener->owner = server;
    xrtAtomic32Init(&listener->owners, 2);
    listener->native = xrtNetListenOwnedV1(server->engine, config, listener, policy);
    if (!listener->native) {
        releaseListener(listener);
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

int xl6XmqttServerListenTcp(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c, uint16* port)
{
    xnetlistenconfig native;
    if (!prepareListener(server, address, c, false, &native)) return 0;
    ServerListener* listener = xrtCalloc(1, sizeof(*listener));
    return listener ? bindListener(server, listener, &native, &tcpAcceptPolicy, port) : 0;
}

static bool captureTlsConfig(ServerTlsListener* listener, size_t maxPacket, xvalue* context)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(context, xl6TlsServerContextHandlePolicyV1Get(), &access)) return false;
    const XL6_TlsServerContextV1* role = access.raw;
    const xtlslimits* limits = xrtTlsContextLimits(role->parameters);
    if (!limits || limits->PlainLimit < XTLS_RECORD_PLAINTEXT_MAX ||
        maxPacket > limits->PlainLimit - XTLS_RECORD_PLAINTEXT_MAX) {
        serverError(XERR_ARGUMENT, "MQTT TLS plaintext limit must allow an extra record");
    } else {
        xtlsserverconfig* config = &listener->config;
        xrtTlsServerConfigInit(config);
        config->Context = role->parameters;
        config->Identity = role->identity;
        config->RequireProtocol = role->requireProtocol;
        if (role->protocols) {
            config->Protocols = role->protocols->views;
            config->ProtocolCount = role->protocols->count;
        }
        if (role->selector.data) {
            config->Select = role->selector.ops->Select;
            config->SelectContext = role->selector.data;
        }
        if (role->resumeLookup.data) {
            config->ResumeOwnedV1 = role->resumeLookup.ops->Lookup;
            config->ResumeContext = role->resumeLookup.data;
            config->ResumeAgeTolerance = role->resumeAgeTolerance;
        }
        /* The immutable role controls every borrowed field through native broker retirement. */
        listener->contextOwner = xrtValueRetain(access.value);
    }
    return xl6NativeHandleAccessEndV1(&access) && listener->contextOwner;
}

static bool captureTlsOptions(ServerTlsListener* listener, xvalue* options)
{
    if (!options) return true;
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(options, xl6TlsStreamOptionsHandlePolicyV1Get(), &access)) return false;
    listener->options = *(const xtlsstreamconfig*)access.raw;
    listener->hasOptions = true;
    return xl6NativeHandleAccessEndV1(&access);
}

static int listenTls(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, xvalue* options, uint16* port)
{
    xnetlistenconfig native;
    if (!prepareListener(server, address, c, true, &native)) return 0;
    ServerTlsListener* listener = xrtCalloc(1, sizeof(*listener));
    if (!listener) return 0;
    listener->base.tls = true;
    if (captureTlsConfig(listener, server->maxPacket, context) && captureTlsOptions(listener, options))
        return bindListener(server, &listener->base, &native, &tlsAcceptPolicy, port);
    releaseListener(&listener->base);
    return 0;
}

int xl6XmqttServerListenTls(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, uint16* port)
{
    return listenTls(server, address, c, context, NULL, port);
}

int xl6XmqttServerListenTlsWithOptions(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, xvalue* options, uint16* port)
{
    return listenTls(server, address, c, context, options, port);
}

static int listenWs(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, xvalue* options, xstrview target, int64 timeout, uint32 maxPending, uint16* port)
{
    xnetlistenconfig native;
    if (!prepareListener(server, address, c, context != NULL, &native)) return 0;
    xhttp1limits limits;
    xrtHttp1LimitsInit(&limits);
    xhttptarget parsed;
    if (target.Size > limits.MaxStartLine - (sizeof("GET  HTTP/1.1\r\n") - 1) ||
        !xrtHttpTargetParse(XRT_STR_LITERAL("GET"), target, &parsed) || parsed.Form != XHTTP_TARGET_ORIGIN)
        return serverError(XERR_ARGUMENT, "MQTT WebSocket target must be a bounded origin-form HTTP target");
    if (timeout <= 0 || timeout > INT32_MAX || !maxPending || maxPending > INT32_MAX)
        return serverError(XERR_RANGE, "MQTT WebSocket upgrade timeout and pending limit must be positive 32-bit values");
    /* A maximum-size incoming frame can include the extended length and mask. */
    size_t frameBytes = server->maxPacket + 14;
    if (!context && c->Stream.ReadLimit < frameBytes)
        return serverError(XERR_RANGE, "MQTT WebSocket listener ReadLimit must include the frame header");
    if (!context && limits.MaxHead > c->Stream.ReadLimit) limits.MaxHead = c->Stream.ReadLimit;
    ServerWsListener* listener = xrtCalloc(1, sizeof(*listener) + target.Size);
    if (!listener) return 0;
    listener->tls.base.tls = context != NULL;
    xrtAtomic32Init(&listener->pending, 0);
    listener->maxPending = maxPending;
    listener->upgradeTimeout = timeout;
    listener->limits = limits;
    memcpy(listener->targetBytes, target.Data, target.Size);
    listener->target = (xstrview){listener->targetBytes, target.Size};
    if (context && (!captureTlsConfig(&listener->tls, frameBytes, context) ||
            !captureTlsOptions(&listener->tls, options))) {
        releaseListener(&listener->tls.base);
        return 0;
    }
    return bindListener(server, &listener->tls.base, &native, &wsAcceptPolicy, port);
}

int xl6XmqttServerListenWs(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xstrview target, int64 timeout, uint32 maxPending, uint16* port)
{
    return listenWs(server, address, c, NULL, NULL, target, timeout, maxPending, port);
}

int xl6XmqttServerListenWss(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, xstrview target, int64 timeout, uint32 maxPending, uint16* port)
{
    return listenWs(server, address, c, context, NULL, target, timeout, maxPending, port);
}

int xl6XmqttServerListenWssWithOptions(XL6XmqttServer* server, xvalue* address, const XL6XmqttServerListenConfig* c,
    xvalue* context, xvalue* options, xstrview target, int64 timeout, uint32 maxPending, uint16* port)
{
    return listenWs(server, address, c, context, options, target, timeout, maxPending, port);
}

int xl6XmqttServerInfo(XL6XmqttServer* server, xmqttserverinfo* info)
{
    return hasServer(server) && xmqttServerInfo(server->native, info);
}

static bool stopServer(XL6XmqttServer* server, bool checkpoint)
{
    if (!hasServer(server)) return false;
    if (checkpoint && xrtNetEngineCurrent(server->engine))
        return serverError(XERR_STATE, "close for checkpoint outside MQTT broker workers");
    xrtAtomic32Store(&server->stopping, 1, XMEMORY_SEQ_CST);
    bool ok = checkpoint ? xmqttServerCloseForCheckpoint(server->native) : xmqttServerClose(server->native);
    xerror* first = ok ? NULL : xrtTakeError();
    for (ServerListener* listener = xrtAtomicPtrLoad(&server->listeners, XMEMORY_SEQ_CST); listener; listener = listener->next) {
        if (xrtNetListenerClose(listener->native)) continue;
        xerror* failure = xrtTakeError();
        if (ok) first = failure;
        else xrtErrorFree(failure);
        ok = false;
    }
    if (first) xrtSetErrorTake(first);
    return ok;
}

bool xl6XmqttServerStop(XL6XmqttServer* server) { return stopServer(server, false); }

bool xl6XmqttServerCloseForCheckpoint(XL6XmqttServer* server) { return stopServer(server, true); }

int xl6XmqttServerVisitRetained(XL6XmqttServer* server, xmqttserverretainedvisitor visit, void* user, bool* complete)
{
    if (!hasServer(server)) return 0;
    *complete = xmqttServerVisitRetained(server->native, visit, user);
    return *complete || !xrtGetError();
}

int xl6XmqttServerVisitSessions(XL6XmqttServer* server, xmqttserversessionvisitor visit, void* user, bool* complete)
{
    if (!hasServer(server)) return 0;
    *complete = xmqttServerVisitSessions(server->native, visit, user);
    return *complete || !xrtGetError();
}

static bool beforeListen(const XL6XmqttServer* server, cstr detail)
{
    return hasServer(server) && (!xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE) || serverError(XERR_STATE, detail));
}

static bool canRestore(const XL6XmqttServer* server)
{
    return beforeListen(server, "restore MQTT broker checkpoint before opening a listener");
}

bool xl6XmqttServerRestoreRetained(XL6XmqttServer* server, const xmqttserverretainedrecord* records, size_t count,
    uint64 elapsed)
{
    return canRestore(server) && xmqttServerRestoreRetained(server->native, records, count, elapsed);
}

bool xl6XmqttServerRestoreSessions(XL6XmqttServer* server, const xmqttserversessionrecord* records, size_t count,
    uint64 elapsed)
{
    return canRestore(server) && xmqttServerRestoreSessions(server->native, records, count, elapsed);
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
        releaseListener(listener);
        listener = next;
    }
    dropAuthorizers(server);
    xl6XmqttDropCallback(&server->retainedOwner);
    xl6XmqttDropCallback(&server->sessionHook.owner);
    xl6XmqttServerRollback(server);
    return true;
}

static bool traceServer(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttServer* server = raw;
    return !server->native && !xrtAtomicPtrLoad(&server->listeners, XMEMORY_ACQUIRE) &&
        !server->connectOwner.reference.Data && !server->topicOwner.reference.Data &&
        !server->auth.stepOwner.reference.Data && !server->auth.releaseOwner.reference.Data &&
        !server->retainedOwner.reference.Data && !server->sessionHook.owner.reference.Data;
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

typedef struct RetainedCommit {
    xmqttserverretainedticket* native;
    xstrview topic;
    const xmqttserverretainedrecord* record;
    double received;
    bool remove;
} RetainedCommit;

struct XL6XmqttServerRetainedRequest {
    RetainedCommit commit;
};

struct XL6XmqttServerRetainedTicket {
    RetainedCommit commit;
    xatomic32 busy;
    /* Only factory rollback can use the callback's stack address. */
    XL6XmqttServerRetainedRequest* request;
};

static bool submitRetained(xmqttserverretainedticket* ticket, xstrview topic,
    const xmqttserverretainedrecord* record, bool remove, double received, void* raw)
{
    const XL6XmqttServer* server = raw;
    XL6XmqttServerRetainedRequest request = {{ticket, topic, record, received, remove}};
    server->retainedSubmit(&request, server->retainedData);
    return !request.commit.native;
}

bool xl6XmqttServerSetRetainedCommit(XL6XmqttServer* server, size_t pendingBytes,
    XL6XmqttServerRetainedSubmit submit, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    if (!beforeListen(server, "configure MQTT retained commit before opening a listener")) return false;
    uint32 expected = 0;
    if (!xrtAtomic32CompareExchange(&server->retainedInstalled, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return serverError(XERR_STATE, "MQTT retained commit hook is already installed");
    bool held = xl6XmqttHoldCallback(&server->retainedOwner, owner);
    if (held) {
        server->retainedSubmit = submit;
        server->retainedData = data;
        if (xmqttServerSetRetainedCommit(server->native, pendingBytes, submitRetained, server)) return true;
        server->retainedSubmit = NULL;
        server->retainedData = NULL;
        xl6XmqttDropCallback(&server->retainedOwner);
    }
    xrtAtomic32Store(&server->retainedInstalled, 0, XMEMORY_RELEASE);
    return false;
}

static bool holdSessionHook(XL6XmqttServer* server, XL6XmqttServerSessionSubmit submit, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    if (!beforeListen(server, "configure MQTT session storage before opening a listener")) return false;
    XL6XmqttServerSessionHook* hook = &server->sessionHook;
    uint32 expected = 0;
    if (!xrtAtomic32CompareExchange(&hook->installed, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return serverError(XERR_STATE, "MQTT session storage hook is already installed");
    if (!xl6XmqttHoldCallback(&hook->owner, owner)) {
        xrtAtomic32Store(&hook->installed, 0, XMEMORY_RELEASE);
        return false;
    }
    hook->submit = submit;
    hook->data = data;
    return true;
}

static bool finishSessionHook(XL6XmqttServerSessionHook* hook, bool installed)
{
    if (installed) return true;
    hook->submit = NULL;
    hook->data = NULL;
    xl6XmqttDropCallback(&hook->owner);
    xrtAtomic32Store(&hook->installed, 0, XMEMORY_RELEASE);
    return false;
}

bool xl6XmqttServerSetSessionReset(XL6XmqttServer* server, XL6XmqttServerSessionSubmit submit, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    return holdSessionHook(server, submit, data, owner) &&
        finishSessionHook(&server->sessionHook,
            xmqttServerSetSessionReset(server->native, xl6XmqttServerSubmitReset, &server->sessionHook));
}

bool xl6XmqttServerSetSessionCommit(XL6XmqttServer* server, XL6XmqttServerSessionSubmit submit, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    return holdSessionHook(server, submit, data, owner) &&
        finishSessionHook(&server->sessionHook,
            xmqttServerSetSessionCommit(server->native, xl6XmqttServerSubmitSession, &server->sessionHook));
}

bool xl6XmqttServerSetSessionTransactions(XL6XmqttServer* server, XL6XmqttServerSessionSubmit submit, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    return holdSessionHook(server, submit, data, owner) &&
        finishSessionHook(&server->sessionHook,
            xmqttServerSetSessionTransactions(server->native, xl6XmqttServerSubmitTransaction, &server->sessionHook));
}

bool xl6XmqttServerEnableOutboundTransactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableOutboundTransactions(server->native);
}

bool xl6XmqttServerEnableQos1Transactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableQos1Transactions(server->native);
}

bool xl6XmqttServerEnableSubscriptionTransactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableSubscriptionTransactions(server->native);
}

bool xl6XmqttServerEnableSessionExpiryTransactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableSessionExpiryTransactions(server->native);
}

bool xl6XmqttServerEnableWillTransactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableWillTransactions(server->native);
}

bool xl6XmqttServerEnableRetainedTransactions(XL6XmqttServer* server)
{
    return beforeListen(server, "enable MQTT transactions before opening a listener") &&
        xmqttServerEnableRetainedTransactions(server->native);
}

static bool activeRetained(const RetainedCommit* commit)
{
    return commit->native || serverError(XERR_STATE, "MQTT retained commit duty was transferred or completed");
}

static bool retainedInfo(const RetainedCommit* commit, XL6XmqttServerRetainedInfo* output)
{
    *output = (XL6XmqttServerRetainedInfo){commit->record->Version, commit->record->RemainingMilliseconds,
        commit->received, commit->remove};
    return true;
}

static bool completeRetained(RetainedCommit* commit, xmqttserverretainedresult result)
{
    if (!activeRetained(commit) || !xmqttServerCompleteRetained(commit->native, result)) return false;
    commit->native = NULL;
    return true;
}

int xl6XmqttServerRetainedRequestTake(XL6XmqttServerRetainedRequest* request, XL6XmqttServerRetainedTicket** output)
{
    if (!activeRetained(&request->commit)) return 0;
    XL6XmqttServerRetainedTicket* ticket = xrtMalloc(sizeof(*ticket));
    if (!ticket) return 0;
    ticket->commit = request->commit;
    ticket->request = request;
    xrtAtomic32Init(&ticket->busy, 0);
    request->commit.native = NULL;
    *output = ticket;
    return 1;
}

void xl6XmqttServerRetainedTicketRollback(XL6XmqttServerRetainedTicket* ticket)
{
    ticket->request->commit.native = ticket->commit.native;
    xrtFree(ticket);
}

static void endRetainedTicket(XL6XmqttServerRetainedTicket* ticket)
{
    xrtAtomic32Store(&ticket->busy, 0, XMEMORY_RELEASE);
}

static bool beginRetainedTicket(XL6XmqttServerRetainedTicket* ticket)
{
    uint32 expected = 0;
    if (!xrtAtomic32CompareExchange(&ticket->busy, &expected, 1, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return serverError(XERR_STATE, "MQTT retained commit ticket is already in use");
    if (activeRetained(&ticket->commit)) return true;
    endRetainedTicket(ticket);
    return false;
}

static bool dropRetainedTicket(void* raw)
{
    XL6XmqttServerRetainedTicket* ticket = raw;
    if (ticket->commit.native && !completeRetained(&ticket->commit, XMQTT_SERVER_RETAINED_UNKNOWN)) return false;
    xrtFree(ticket);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttServerRetainedTicketPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.server.retained_ticket", .watchAlignment = 1,
    .callAlignment = 1, .Destroy = dropRetainedTicket, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XmqttServerRetainedRequestInfo(XL6XmqttServerRetainedRequest* request, XL6XmqttServerRetainedInfo* output)
{ return activeRetained(&request->commit) && retainedInfo(&request->commit, output); }

xbytesview xl6XmqttServerRetainedRequestTopic(XL6XmqttServerRetainedRequest* request)
{ return activeRetained(&request->commit) ? bytesFromText(request->commit.topic) : (xbytesview){0}; }

xbytesview xl6XmqttServerRetainedRequestPublisher(XL6XmqttServerRetainedRequest* request)
{ return activeRetained(&request->commit) ? bytesFromText(request->commit.record->PublisherId) : (xbytesview){0}; }

xbytesview xl6XmqttServerRetainedRequestPublish(XL6XmqttServerRetainedRequest* request)
{ return activeRetained(&request->commit) ? request->commit.record->Publish : (xbytesview){0}; }

bool xl6XmqttServerRetainedRequestComplete(XL6XmqttServerRetainedRequest* request, xmqttserverretainedresult result)
{ return completeRetained(&request->commit, result); }

int xl6XmqttServerRetainedTicketInfo(XL6XmqttServerRetainedTicket* ticket, XL6XmqttServerRetainedInfo* output)
{
    if (!beginRetainedTicket(ticket)) return 0;
    retainedInfo(&ticket->commit, output);
    endRetainedTicket(ticket);
    return 1;
}

/* Materialize each requested span before another thread can finish the duty. */
xvalue* xl6XmqttServerRetainedTicketTopic(XL6XmqttServerRetainedTicket* ticket)
{
    if (!beginRetainedTicket(ticket)) return NULL;
    xvalue* copy = xrtValueBytes(bytesFromText(ticket->commit.topic));
    endRetainedTicket(ticket);
    return copy;
}

xvalue* xl6XmqttServerRetainedTicketPublisher(XL6XmqttServerRetainedTicket* ticket)
{
    if (!beginRetainedTicket(ticket)) return NULL;
    xvalue* copy = xrtValueBytes(bytesFromText(ticket->commit.record->PublisherId));
    endRetainedTicket(ticket);
    return copy;
}

xvalue* xl6XmqttServerRetainedTicketPublish(XL6XmqttServerRetainedTicket* ticket)
{
    if (!beginRetainedTicket(ticket)) return NULL;
    xvalue* copy = xrtValueBytes(ticket->commit.record->Publish);
    endRetainedTicket(ticket);
    return copy;
}

bool xl6XmqttServerRetainedTicketComplete(XL6XmqttServerRetainedTicket* ticket, xmqttserverretainedresult result)
{
    if (!beginRetainedTicket(ticket)) return false;
    bool completed = completeRetained(&ticket->commit, result);
    endRetainedTicket(ticket);
    return completed;
}

xbytesview xl6XmqttServerRetainedPublisher(const xmqttserverretainedrecord* record)
{ return bytesFromText(record->PublisherId); }

xbytesview xl6XmqttServerRetainedPublish(const xmqttserverretainedrecord* record) { return record->Publish; }
xbytesview xl6XmqttServerSessionData(const xmqttserversessionrecord* record) { return record->Data; }
xbytesview xl6XmqttServerSessionGroup(const xmqttserversessionrecord* record) { return record->Group; }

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

xmqttserverauthphase xl6XmqttServerAuthPhase(const XL6XmqttServerAuthRequest* request)
{ return request->native->Phase; }

xbytesview xl6XmqttServerAuthClientId(const XL6XmqttServerAuthRequest* request)
{ return bytesFromText(request->native->ClientId); }

xbytesview xl6XmqttServerAuthMethod(const XL6XmqttServerAuthRequest* request)
{ return bytesFromText(request->native->Method); }

xbytesview xl6XmqttServerAuthData(const XL6XmqttServerAuthRequest* request)
{ return request->native->Data; }

XL6XmqttServerConnect* xl6XmqttServerAuthConnect(XL6XmqttServerAuthRequest* request)
{ return request->connect.packet ? &request->connect : NULL; }

static XL6XmqttServerAuthExchange* ensureAuthExchange(void** slot)
{
    if (!*slot) *slot = xrtCalloc(1, sizeof(XL6XmqttServerAuthExchange));
    return *slot;
}

int xl6XmqttServerAuthExchangeValue(const XL6XmqttServerAuthExchange* exchange, xvalue** output)
{
    *output = exchange && exchange->state ? xrtValueRetain(exchange->state) : xrtValueNull();
    return *output ? 0 : -1;
}

int xl6XmqttServerAuthGetExchange(const XL6XmqttServerAuthRequest* request, xvalue** output)
{ return xl6XmqttServerAuthExchangeValue(*request->exchange, output); }

bool xl6XmqttServerAuthSetExchange(XL6XmqttServerAuthRequest* request, xvalue* state)
{
    const bool present = state && xrtValueType(state) != XVALUE_NULL;
    XL6XmqttServerAuthExchange* exchange = present ? ensureAuthExchange(request->exchange) : *request->exchange;
    if (!exchange) return !present;
    xvalue* retained = present ? xrtValueRetain(state) : NULL;
    if (present && !retained) return false;
    xvalue* old = exchange->state;
    exchange->state = retained;
    xrtValueRelease(old);
    return true;
}

bool xl6XmqttServerAuthSetReply(XL6XmqttServerAuthRequest* request, xvalue* value)
{
    static const uint8 empty;
    xbytesview view = {0};
    const bool present = value && xrtValueType(value) != XVALUE_NULL;
    if (present && !xrtValueGetBytes(value, &view))
        return serverError(XERR_TYPE, "expected MQTT authentication reply bytes");
    if (present && !view.Data) view.Data = &empty;
    XL6XmqttServerAuthExchange* exchange = present ? ensureAuthExchange(request->exchange) : *request->exchange;
    if (!exchange) return !present;
    xvalue* retained = present ? xrtValueRetain(value) : NULL;
    if (present && !retained) return false;
    xvalue* old = exchange->reply;
    exchange->reply = retained;
    *request->reply = view;
    xrtValueRelease(old);
    return true;
}

bool xl6XmqttServerAuthOmitReply(XL6XmqttServerAuthRequest* request)
{ return xl6XmqttServerAuthSetReply(request, NULL); }
