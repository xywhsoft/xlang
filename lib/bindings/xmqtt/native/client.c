#include "xmqtt_reconnect_internal.h"
#include "xmqtt_session_internal.h"
#include "xmqtt_store_writer_internal.h"
#include "xmqtt_worker_internal.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <xl_foreign_net.h>
#include <string.h>

struct XL6XmqttClient {
    bool active;
    xmqttclient* native;
    XL6XmqttClientCallbackOwner owner;
    XL6XmqttSession* session;
    XL6XmqttStoreWriter* writer;
    XL6_ForeignView *sessionView, *writerView;
    XL6XmqttClientCallbackOwner clockOwner;
    XL6XmqttStoreClock clock;
    void* clockData;
    XL6_ExecutionResourceV1* resolverOwner;
};

typedef struct ClientTlsInput {
    const XL6XmqttClientTlsOptions* options;
    const xvalue* context;
    xtlsidentity* identity;
    xtlsresume* resume;
    xstrview serverName, verifyName;
} ClientTlsInput;

typedef struct ClientWsInput {
    const XL6XmqttWsConnectOptions* options;
    xstrview httpHost, target, origin;
    const xhttpfield* fields;
    size_t fieldCount;
    bool fromUri;
} ClientWsInput;

typedef struct ClientEndpoint {
    xvalue* value;
    const xmqttclientdialconfig* dial;
    xstrview host;
    uint16 port;
    bool hostname;
    const xmqttauthconfig* auth;
    const ClientTlsInput* tls;
    const ClientWsInput* ws;
} ClientEndpoint;

static bool clientError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.client", 1, message);
    return false;
}

_Static_assert(offsetof(XL6XmqttClientConfig, CloseTimeout) == offsetof(xmqttclientconfig, Notify),
    "scalar MQTT client config prefix");

void xl6XmqttProjectClientConfig(const xmqttclientconfig* native, XL6XmqttClientConfig* output)
{
    memcpy(output, native, offsetof(xmqttclientconfig, Notify));
    output->CloseTimeout = native->CloseTimeout;
}

void xl6XmqttApplyClientConfig(xmqttclientconfig* output, const XL6XmqttClientConfig* config)
{
    memcpy(output, config, offsetof(xmqttclientconfig, Notify));
    output->CloseTimeout = config->CloseTimeout;
}

int xl6XmqttClientDefaults(XL6XmqttClientConfig* output)
{
    xmqttclientconfig native;
    if (!xmqttClientConfigInit(&native)) return 0;
    xl6XmqttProjectClientConfig(&native, output);
    return 1;
}

int xl6XmqttClientDialDefaults(xmqttclientdialconfig* output)
{
    return xmqttClientDialConfigInit(output);
}

int xl6XmqttClientAuthDefaults(xmqttauthconfig* output)
{
    return xmqttAuthConfigInit(output);
}

int xl6XmqttClientTlsDefaults(XL6XmqttClientTlsOptions* output)
{
    xmqttclienttlsconfig native;
    if (!xmqttClientTlsConfigInit(&native)) return 0;
    xtlsclientauthconfigv1 identity;
    xrtTlsClientAuthConfigInitV1(&identity);
    *output = (XL6XmqttClientTlsOptions){
        .Stream = native.Stream, .Dial = native.Dial, .MaxMetadataBytes = native.MaxMetadataBytes,
        .ServerNameFromHost = native.ServerNameFromHost, .MaxCertificates = identity.MaxCertificates,
        .MaxCertificateBytes = identity.MaxCertificateBytes, .MaxTranscriptBytes = identity.MaxTranscriptBytes,
        .RequireCertificate = identity.RequireCertificate, .ResumeOnly = native.Session.ResumeOnly
    };
    return 1;
}

int xl6XmqttClientAllocate(XL6XmqttClient** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttClientRollback(XL6XmqttClient* client) { xrtFree(client); }

bool xl6XmqttHoldCallback(XL6XmqttClientCallbackOwner* slot, const XL6XmqttClientCallbackOwner* owner)
{
    if (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop)
        return clientError("MQTT connection requires a retained callback");
    if (!owner->Hold(owner->reference.Data)) return false;
    *slot = *owner;
    return true;
}

void xl6XmqttDropCallback(XL6XmqttClientCallbackOwner* slot)
{
    if (!slot->reference.Data) return;
    XL6XmqttClientCallbackOwner owner = *slot;
    *slot = (XL6XmqttClientCallbackOwner){0};
    xerror* previous = xrtTakeError();
    (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

static void releaseDependencies(XL6XmqttClient* client)
{
    xerror* previous = xrtTakeError();
    xl6XmqttDropCallback(&client->clockOwner);
    client->clock = NULL;
    client->clockData = NULL;
    if (client->resolverOwner) {
        xl6ExecutionResourceReleaseV1(client->resolverOwner);
        client->resolverOwner = NULL;
    }
    if (client->writer) {
        xl6XmqttStoreWriterReleaseClient(client->writer);
        client->writer = NULL;
    }
    if (client->session) {
        xl6XmqttSessionReleaseClient(client->session);
        client->session = NULL;
    }
    (void)xl6ForeignViewReleaseV1(client->writerView);
    client->writerView = NULL;
    (void)xl6ForeignViewReleaseV1(client->sessionView);
    client->sessionView = NULL;
    if (previous) xrtSetErrorTake(previous);
}

static bool destroy(void* raw)
{
    XL6XmqttClient* client = raw;
    if (!xmqttClientDestroy(client->native)) return false;
    xl6XmqttDropCallback(&client->owner);
    releaseDependencies(client);
    xl6XmqttClientRollback(client);
    return true;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttClient* client = raw;
    return !client->native && !client->owner.reference.Data && !client->sessionView && !client->writerView &&
        !client->resolverOwner;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.client", .watchAlignment = 1,
    .callBytes = sizeof(XL6XmqttCallScope), .callAlignment = _Alignof(XL6XmqttCallScope),
    .Destroy = destroy, .TraceRaw = trace,
    .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd,
    .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE | XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE |
        XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

bool xl6XmqttBorrowNetHandle(xvalue* value, const XL6_NativeHandlePolicyV1* policy, XL6_NativeHandleAccessV1* access)
{
    xvalue* handle = xrtValueObjectGet(value, (xstrview){"handle", sizeof("handle") - 1});
    return xl6NativeHandleAccessBeginV1(handle, policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
}

static bool releaseTlsIdentity(void* raw)
{
    xrtTlsIdentityRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttClientTlsIdentityPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.client.tls.identity", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseTlsIdentity, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool releaseTlsResume(void* raw)
{
    xrtTlsResumeRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttClientTlsResumeTicketPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.client.tls.resume", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseTlsResume, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XmqttClientTlsIdentityFrom(xvalue* identity, xtlsidentity** output)
{
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6XmqttBorrowNetHandle(identity, xl6TlsIdentityHandlePolicyV1Get(), &access)) return -1;
    xtlsidentity* owned = xrtTlsIdentityRetain(access.raw);
    if (!xl6NativeHandleAccessEndV1(&access) || !owned) {
        xrtTlsIdentityRelease(owned);
        return -1;
    }
    *output = owned;
    return 0;
}

static bool submitAuthenticated(const ClientEndpoint* target, void* address, xnetresolver* resolver,
    xnetengine* engine, uint64 affinity, const xmqttclientconfig* config, xmqttsession* session,
    const xmqttclientstoreconfig* store, const xmqttpacket* request, xmqttclient** result)
{
    const xmqttauthconfig* auth = target->auth;
    if (target->hostname) {
        if (store) return xmqttClientDialStoreAuth(engine, resolver, target->host, target->port, affinity,
            config, target->dial, auth, session, store, request, result);
        if (session) return xmqttClientDialSessionAuth(engine, resolver, target->host, target->port, affinity,
            config, target->dial, auth, session, request, result);
        return xmqttClientDialAuth(engine, resolver, target->host, target->port, affinity, config,
            target->dial, auth, request, result);
    }
    if (target->dial) {
        if (store) return xmqttClientDialAddressesStoreAuth(engine, address, affinity, config, target->dial,
            auth, session, store, request, result);
        if (session) return xmqttClientDialAddressesSessionAuth(engine, address, affinity, config, target->dial,
            auth, session, request, result);
        return xmqttClientDialAddressesAuth(engine, address, affinity, config, target->dial, auth, request, result);
    }
    if (store) return xmqttClientConnectStoreAuth(engine, address, affinity, config, auth, session, store, request, result);
    if (session) return xmqttClientConnectSessionAuth(engine, address, affinity, config, auth, session, request, result);
    return xmqttClientConnectAuth(engine, address, affinity, config, auth, request, result);
}

static bool submitConnect(const ClientEndpoint* target, void* address, xnetresolver* resolver,
    xnetengine* engine, uint64 affinity, const xmqttclientconfig* config, xmqttsession* session,
    const xmqttclientstoreconfig* store, const xmqttpacket* request, xmqttclient** result)
{
    if (target->auth)
        return submitAuthenticated(target, address, resolver, engine, affinity, config, session, store, request, result);
    if (target->hostname) {
        if (store) return xmqttClientDialStore(engine, resolver, target->host, target->port, affinity,
            config, target->dial, session, store, request, result);
        if (session) return xmqttClientDialSession(engine, resolver, target->host, target->port, affinity,
            config, target->dial, session, request, result);
        return xmqttClientDial(engine, resolver, target->host, target->port, affinity, config,
            target->dial, request, result);
    }
    if (target->dial) {
        if (store) return xmqttClientDialAddressesStore(engine, address, affinity, config, target->dial,
            session, store, request, result);
        if (session) return xmqttClientDialAddressesSession(engine, address, affinity, config, target->dial,
            session, request, result);
        return xmqttClientDialAddresses(engine, address, affinity, config, target->dial, request, result);
    }
    if (store) return xmqttClientConnectStore(engine, address, affinity, config, session, store, request, result);
    if (session) return xmqttClientConnectSession(engine, address, affinity, config, session, request, result);
    return xmqttClientConnect(engine, address, affinity, config, request, result);
}

typedef struct ClientAdmission {
    XL6XmqttClient* client;
    const ClientEndpoint* target;
    uint64 affinity;
    const XL6XmqttClientConfig* config;
    XL6XmqttPacket* packet;
    XL6XmqttProperties *properties, *will;
    xmqttclientnotify notify;
    void* data;
    const XL6XmqttClientCallbackOwner* owner;
    xmqttsession* session;
    const xmqttclientstoreconfig* store;
} ClientAdmission;

static bool submitTls(const ClientAdmission* call, const xtlsclientconfig* sessionOptions, void* address,
    xnetresolver* resolver, xnetengine* engine, const xmqttclientconfig* config, const xmqttpacket* request);

static bool submitWs(const ClientAdmission* call, const xtlsclientconfig* sessionOptions, void* address,
    xnetresolver* resolver, xnetengine* engine, const xmqttclientconfig* config, const xmqttpacket* request);

static bool admitConnection(xnetengine* engine, const xtlsclientconfig* tls, void* raw)
{
    const ClientAdmission* call = raw;
    XL6XmqttClient* client = call->client;
    const ClientEndpoint* target = call->target;
    if (!engine) return clientError("MQTT connection requires a running NetEngine");
    XL6_NativeHandleAccessV1 addressAccess = {0};
    const XL6_NativeHandlePolicyV1* policy = target->hostname ? xl6NetResolverHandlePolicyV1Get() :
        target->dial ? xl6NetAddressListHandlePolicyV1Get() : xl6NetAddressHandlePolicyV1Get();
    if (target->value && !xl6XmqttBorrowNetHandle(target->value, policy, &addressAccess)) return false;
    XL6_ExecutionScopeV1 resolverScope = {0};
    XL6XmqttPacketLoan packetLoan;
    XL6XmqttPropertyLoans propertyLoans = {0};
    bool connected = false, targetReady = !target->hostname;
    if (target->hostname && xl6ExecutionResourceEnterV1(addressAccess.raw, true, &resolverScope)) {
        if (resolverScope.resolver) {
            client->resolverOwner = xl6ExecutionResourceRetainV1(addressAccess.raw);
            targetReady = client->resolverOwner != NULL;
        } else clientError("MQTT hostname dialing requires an open NetResolver");
    }
    if (targetReady && xl6XmqttPacketBorrowDescriptor(call->packet, &packetLoan)) {
        xmqttpacket prepared;
        const xmqttpacket* request = xl6XmqttWithProperties(packetLoan.descriptor, call->properties, call->will,
            &propertyLoans, &prepared);
        if (request && (!call->notify || xl6XmqttHoldCallback(&client->owner, call->owner))) {
            xmqttclientconfig options;
            xl6XmqttApplyClientConfig(&options, call->config);
            options.Notify = call->notify;
            options.User = call->data;
            if (target->ws)
                connected = submitWs(call, tls, addressAccess.raw, resolverScope.resolver, engine, &options, request);
            else if (tls)
                connected = submitTls(call, tls, addressAccess.raw, resolverScope.resolver, engine, &options, request);
            else
                connected = submitConnect(target, addressAccess.raw, resolverScope.resolver, engine, call->affinity,
                    &options, call->session, call->store, request, &client->native);
            if (!client->native) xl6XmqttDropCallback(&client->owner);
        }
        xl6XmqttEndPropertyLoans(&propertyLoans);
        xl6XmqttPacketEndDescriptor(call->packet);
    }
    if (resolverScope.resource) xl6ExecutionResourceLeaveV1(&resolverScope);
    bool ended = !target->value || xl6NativeHandleAccessEndV1(&addressAccess);
    return connected && ended;
}

static bool connectTcp(XL6XmqttClient* client, xvalue* engine, const ClientEndpoint* target, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xmqttsession* session, const xmqttclientstoreconfig* store)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    ClientAdmission call = {client, target, affinity, config, packet, properties, will, notify, data, owner,
        session, store};
    if (target->tls) {
        if (!target->tls->context || xrtValueType(target->tls->context) == XVALUE_NULL)
            return clientError("MQTT TLS requires a client context");
        const xstrview handle = XRT_STR_LITERAL("handle");
        const xvalue* engineHandle = xrtValueObjectGet(engine, handle);
        const xvalue* tlsHandle = xrtValueObjectGet(target->tls->context, handle);
        if (!engineHandle || !tlsHandle) return false;
        return xl6ForeignNetClientVisitV1(engineHandle, tlsHandle, admitConnection, &call);
    }
    XL6_NativeHandleAccessV1 engineAccess = {0};
    if (!xl6XmqttBorrowNetHandle(engine, xl6NetEngineHandlePolicyV1Get(), &engineAccess)) return false;
    XL6_ExecutionScopeV1 scope = {0};
    bool entered = xl6ExecutionResourceEnterV1(engineAccess.raw, true, &scope);
    bool connected = entered && admitConnection(scope.engine, NULL, &call);
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    bool engineEnded = xl6NativeHandleAccessEndV1(&engineAccess);
    return connected && engineEnded;
}

bool xl6XmqttClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL, NULL);
}

static xmqttsession* claimSession(XL6XmqttClient* client, XL6_ForeignView* view)
{
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(view, &call, NULL, 0)) return NULL;
    xmqttsession* native = NULL;
    client->sessionView = xl6ForeignViewRetainV1(view);
    if (client->sessionView) {
        native = xl6XmqttSessionClaimClient(call.raw);
        if (native) client->session = call.raw;
    }
    return xl6ForeignViewCallEndV1(&call) ? native : NULL;
}

static bool connectSession(XL6XmqttClient* client, xvalue* engine, const ClientEndpoint* target, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6_ForeignView* sessionView, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    xmqttsession* session = claimSession(client, sessionView);
    bool connected = session && connectTcp(client, engine, target, affinity, config, packet, properties, will,
        notify, data, owner, session, NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

static bool readWall(void* raw, uint64* output)
{
    const XL6XmqttClient* client = raw;
    return xl6XmqttCallStoreClock(client->clock, client->clockData, output);
}

static bool connectStore(XL6XmqttClient* client, xvalue* engine, const ClientEndpoint* target, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6_ForeignView* sessionView, XL6_ForeignView* writerView,
    XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    if (!clock) return clientError("MQTT store connection requires a clock");
    xmqttsession* session = claimSession(client, sessionView);
    XL6_ForeignViewCallV1 call = {0};
    XL6XmqttCallScope storage;
    bool connected = false;
    if (session && xl6ForeignViewCallBeginV1(writerView, &call, &storage, sizeof(storage))) {
        client->writerView = xl6ForeignViewRetainV1(writerView);
        xmqttstorewrite* writer = client->writerView ? xl6XmqttStoreWriterClaimClient(call.raw) : NULL;
        if (writer) {
            client->writer = call.raw;
            if (xl6XmqttHoldCallback(&client->clockOwner, clockOwner)) {
                client->clock = clock;
                client->clockData = clockData;
                const xmqttclientstoreconfig store = {sizeof(store), writer, readWall, client};
                connected = connectTcp(client, engine, target, affinity, config, packet, properties, will,
                    notify, data, owner, session, &store);
            }
        }
        if (!xl6ForeignViewCallEndV1(&call)) connected = false;
    }
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientConnectSession(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientConnectStore(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = NULL};
    bool connected = connectTcp(client, engine, &target, affinity, config, packet, properties, will,
        notify, data, owner, NULL, NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL, NULL);
}

bool xl6XmqttClientDialSession(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6_ForeignView* session,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = NULL};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialAddressesSession(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = NULL};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialAddressesStore(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientConnectAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote, .auth = auth};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL, NULL);
}

bool xl6XmqttClientConnectSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote, .auth = auth};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientConnectStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock clock, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = remote, .auth = auth};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = auth};
    bool connected = connectTcp(client, engine, &target, affinity, config, packet, properties, will,
        notify, data, owner, NULL, NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientDialAddressesAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial, .auth = auth};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL, NULL);
}

bool xl6XmqttClientDialSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = auth};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialAddressesSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial, .auth = auth};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock clock, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true, .auth = auth};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientDialAddressesStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth,
    XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock clock, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    const ClientEndpoint target = {.value = addresses, .dial = dial, .auth = auth};
    return connectStore(client, engine, &target, affinity, config, session, writer, clock, clockData,
        clockOwner, packet, properties, will, notify, data, owner);
}

static bool dispatchTls(const ClientAdmission* call, const xmqttclienttlsconfig* options, void* address,
    xnetresolver* resolver, xnetengine* engine, const xmqttclientconfig* config, const xmqttpacket* request)
{
    const ClientEndpoint* target = call->target;
    if (!target->dial) {
        if (call->store) {
            if (target->auth) return xmqttClientTlsConnectStoreAuth(engine, address, call->affinity, config, options,
                target->auth, call->session, call->store, request, &call->client->native);
            return xmqttClientTlsConnectStore(engine, address, call->affinity, config, options, call->session, call->store, request, &call->client->native);
        }
        if (call->session) {
            if (target->auth) return xmqttClientTlsConnectSessionAuth(engine, address, call->affinity, config, options, target->auth, call->session, request, &call->client->native);
            return xmqttClientTlsConnectSession(engine, address, call->affinity, config, options, call->session, request, &call->client->native);
        }
        if (target->auth) return xmqttClientTlsConnectAuth(engine, address, call->affinity, config, options, target->auth, request, &call->client->native);
        return xmqttClientTlsConnect(engine, address, call->affinity, config, options, request, &call->client->native);
    }
    if (target->hostname) {
        if (call->store) {
            if (target->auth) return xmqttClientTlsDialStoreAuth(engine, resolver, target->host, target->port, call->affinity, config,
                options, target->auth, call->session, call->store, request, &call->client->native);
            return xmqttClientTlsDialStore(engine, resolver, target->host, target->port, call->affinity, config,
                options, call->session, call->store, request, &call->client->native);
        }
        if (call->session) {
            if (target->auth) return xmqttClientTlsDialSessionAuth(engine, resolver, target->host, target->port, call->affinity, config,
                options, target->auth, call->session, request, &call->client->native);
            return xmqttClientTlsDialSession(engine, resolver, target->host, target->port, call->affinity,
                config, options, call->session, request, &call->client->native);
        }
        if (target->auth) return xmqttClientTlsDialAuth(engine, resolver, target->host, target->port, call->affinity,
            config, options, target->auth, request, &call->client->native);
        return xmqttClientTlsDial(engine, resolver, target->host, target->port, call->affinity, config, options, request, &call->client->native);
    }
    {
        if (call->store) {
            if (target->auth) return xmqttClientTlsDialAddressesStoreAuth(engine, address, call->affinity, config, options,
                target->auth, call->session, call->store, request, &call->client->native);
            return xmqttClientTlsDialAddressesStore(engine, address, call->affinity, config, options, call->session, call->store, request, &call->client->native);
        }
        if (call->session) {
            if (target->auth) return xmqttClientTlsDialAddressesSessionAuth(engine, address, call->affinity, config, options, target->auth, call->session, request, &call->client->native);
            return xmqttClientTlsDialAddressesSession(engine, address, call->affinity, config, options, call->session, request, &call->client->native);
        }
        if (target->auth) return xmqttClientTlsDialAddressesAuth(engine, address, call->affinity, config, options, target->auth, request, &call->client->native);
        return xmqttClientTlsDialAddresses(engine, address, call->affinity, config, options, request, &call->client->native);
    }
}

static xmqttclienttlsconfig makeTlsConfig(const ClientTlsInput* tls, const xtlsclientconfig* sessionOptions,
    xtlsclientauthconfigv1* auth)
{
    const XL6XmqttClientTlsOptions* options = tls->options;
    xmqttclienttlsconfig native = {
        .Size = sizeof(native), .Session = *sessionOptions, .Stream = options->Stream, .Dial = options->Dial,
        .MaxMetadataBytes = options->MaxMetadataBytes, .ServerNameFromHost = options->ServerNameFromHost
    };
    native.Session.ServerName = tls->serverName;
    native.Session.VerifyName = tls->verifyName;
    if (tls->resume) native.Session.Resume = tls->resume;
    if (options->ResumeOnly) native.Session.ResumeOnly = true;

    if (tls->identity) {
        *auth = (xtlsclientauthconfigv1){
            .Size = sizeof(*auth), .Identity = tls->identity, .MaxCertificates = options->MaxCertificates,
            .MaxCertificateBytes = options->MaxCertificateBytes, .MaxTranscriptBytes = options->MaxTranscriptBytes,
            .RequireCertificate = options->RequireCertificate
        };
        native.ClientAuth = auth;
    }
    return native;
}

static bool submitTls(const ClientAdmission* call, const xtlsclientconfig* sessionOptions, void* address,
    xnetresolver* resolver, xnetengine* engine, const xmqttclientconfig* config, const xmqttpacket* request)
{
    xtlsclientauthconfigv1 auth;
    xmqttclienttlsconfig native = makeTlsConfig(call->target->tls, sessionOptions, &auth);
    return dispatchTls(call, &native, address, resolver, engine, config, request);
}

static bool submitWs(const ClientAdmission* call, const xtlsclientconfig* sessionOptions, void* address,
    xnetresolver* resolver, xnetengine* engine, const xmqttclientconfig* config, const xmqttpacket* request)
{
    const ClientEndpoint* target = call->target;
    const ClientWsInput* ws = target->ws;
    const XL6XmqttWsConnectOptions* options = ws->options;
    const XL6XmqttWsOptions* stream = &options->WebSocket;
    xmqttclientwsconnectconfig native = {
        .Size = sizeof(native),
        .WebSocket = {
            .Size = sizeof(xmqttclientwsconfig),
            .Stream = {
                .Role = XWS_ROLE_CLIENT, .Protocol = XRT_STR_LITERAL("mqtt"), .MessageLimit = stream->MessageLimit,
                .FrameLimit = stream->FrameLimit, .SendLimit = stream->SendLimit, .ControlReserve = stream->ControlReserve,
                .CloseTimeout = stream->CloseTimeout, .AutoPong = stream->AutoPong
            },
            .MaxStagedBytes = stream->MaxStagedBytes, .KeepStagedBytes = stream->KeepStagedBytes,
            .Session = call->store ? NULL : call->session, .Auth = options->EnhancedAuth ? &options->Auth : NULL
        },
        .Dial = options->Dial, .Head = options->Head, .MaxWriteBytes = options->MaxWriteBytes,
        .MaxInformationalResponses = options->MaxInformationalResponses, .Host = ws->httpHost,
        .Target = ws->target, .Origin = ws->origin, .Fields = ws->fields, .FieldCount = ws->fieldCount
    };
    xmqttclienttlsconfig secure;
    xtlsclientauthconfigv1 auth;
    if (sessionOptions) secure = makeTlsConfig(target->tls, sessionOptions, &auth);
    xmqttclient** result = &call->client->native;
    if (ws->fromUri) {
        if (call->store) {
            if (sessionOptions) return xmqttClientWssConnectUriStore(engine, resolver, target->host, call->affinity,
                config, &native, &secure, call->session, call->store, request, result);
            return xmqttClientWsConnectUriStore(engine, resolver, target->host, call->affinity,
                config, &native, call->session, call->store, request, result);
        }
        if (sessionOptions) return xmqttClientWssConnectUri(engine, resolver, target->host, call->affinity,
            config, &native, &secure, request, result);
        return xmqttClientWsConnectUri(engine, resolver, target->host, call->affinity, config, &native, request, result);
    }
    if (target->hostname) {
        if (sessionOptions) return xmqttClientWssDial(engine, resolver, target->host, target->port, call->affinity,
            config, &native, &secure, request, result);
        return xmqttClientWsDial(engine, resolver, target->host, target->port, call->affinity, config, &native, request, result);
    }
    if (target->dial) {
        if (sessionOptions) return xmqttClientWssDialAddresses(engine, address, call->affinity, config, &native, &secure,
            request, result);
        return xmqttClientWsDialAddresses(engine, address, call->affinity, config, &native, request, result);
    }
    if (sessionOptions) return xmqttClientWssConnect(engine, address, call->affinity, config, &native, &secure, request, result);
    return xmqttClientWsConnect(engine, address, call->affinity, config, &native, request, result);
}

typedef struct ReconnectRoute {
    XL6XmqttReconnectAttempt* attempt;
    const ClientEndpoint* target;
    const XL6XmqttClientConfig* options;
} ReconnectRoute;

static bool invokeReconnectRoute(xnetengine* engine, const xtlsclientconfig* tls, void* raw)
{
    const ReconnectRoute* route = raw;
    XL6XmqttReconnectAttempt* attempt = route->attempt;
    const ClientEndpoint* target = route->target;
    if (engine != attempt->engine) return xl6XmqttReconnectError("Reconnect factory changed its Engine");

    XL6_NativeHandleAccessV1 endpoint = {0};
    if (target->value) {
        const XL6_NativeHandlePolicyV1* policy = target->hostname ? xl6NetResolverHandlePolicyV1Get() :
            target->dial ? xl6NetAddressListHandlePolicyV1Get() : xl6NetAddressHandlePolicyV1Get();
        if (!xl6XmqttBorrowNetHandle(target->value, policy, &endpoint)) return false;
    }
    XL6_ExecutionScopeV1 resolverScope = {0};
    bool ready = !target->hostname;
    if (target->hostname && xl6ExecutionResourceEnterV1(endpoint.raw, true, &resolverScope)) {
        if (resolverScope.resolver) {
            attempt->resolver = xl6ExecutionResourceRetainV1(endpoint.raw);
            ready = attempt->resolver != NULL;
        } else xl6XmqttReconnectError("Reconnect factory requires a running NetResolver");
    }

    bool connected = false;
    if (ready) {
        xmqttclientconfig config = *attempt->config;
        xl6XmqttApplyClientConfig(&config, route->options);
        if (target->ws || tls) {
            XL6XmqttClient temporary = {0};
            const ClientAdmission call = {.client = &temporary, .target = target, .affinity = attempt->affinity,
                .session = attempt->session, .store = attempt->store};
            connected = target->ws
                ? submitWs(&call, tls, endpoint.raw, resolverScope.resolver, engine, &config, attempt->packet)
                : submitTls(&call, tls, endpoint.raw, resolverScope.resolver, engine, &config, attempt->packet);
            attempt->client = temporary.native;
        } else {
            connected = submitConnect(target, endpoint.raw, resolverScope.resolver, engine, attempt->affinity,
                &config, attempt->session, attempt->store, attempt->packet, &attempt->client);
        }
    }
    if (resolverScope.resource) xl6ExecutionResourceLeaveV1(&resolverScope);
    if (!attempt->client && attempt->resolver) {
        xl6ExecutionResourceReleaseV1(attempt->resolver);
        attempt->resolver = NULL;
    }
    bool ended = !target->value || xl6NativeHandleAccessEndV1(&endpoint);
    return connected && ended;
}

static bool reconnectFactoryConnect(XL6XmqttReconnectAttempt* attempt, const ClientEndpoint* target,
    const XL6XmqttClientConfig* options)
{
    if (attempt->client || attempt->rejected) return xl6XmqttReconnectError("Reconnect factory already decided");
    if (attempt->store && target->ws && !target->ws->fromUri) {
        attempt->status = XMQTT_STATUS_UNSUPPORTED;
        xrtSetErrorInfo(XERR_UNSUPPORTED, "xlang.xmqtt.reconnect", 1, "durable WebSocket reconnect requires a URI");
        return false;
    }
    ReconnectRoute route = {attempt, target, options};
    xerror* prior = xrtTakeError();
    bool connected;
    if (target->tls) {
        const xstrview key = XRT_STR_LITERAL("handle");
        const xvalue* tls = xrtValueObjectGet(target->tls->context, key);
        connected = tls && xl6ForeignNetClientVisitV1(attempt->engineHandle, tls, invokeReconnectRoute, &route);
    } else connected = invokeReconnectRoute(attempt->engine, NULL, &route);
    if (!connected && !attempt->client) {
        xerrkind error = xrtErrorKind(xrtGetError());
        attempt->status = error == XERR_MEMORY ? XMQTT_STATUS_MEMORY :
            error == XERR_UNSUPPORTED ? XMQTT_STATUS_UNSUPPORTED : XMQTT_STATUS_INITIALIZATION;
    }
    if (xrtGetError()) xrtErrorFree(prior);
    else if (prior) xrtSetErrorTake(prior);
    return connected;
}

bool xl6XmqttReconnectAttemptConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config)
{
    const ClientEndpoint endpoint = {.value = remote};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptConnectAuth(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth)
{
    const ClientEndpoint endpoint = {.value = remote, .auth = auth};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial)
{
    const ClientEndpoint endpoint = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptDialAuth(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth)
{
    const ClientEndpoint endpoint = {.value = resolver, .dial = dial, .host = host, .port = port, .hostname = true,
        .auth = auth};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial)
{
    const ClientEndpoint endpoint = {.value = addresses, .dial = dial};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptDialAddressesAuth(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth)
{
    const ClientEndpoint endpoint = {.value = addresses, .dial = dial, .auth = auth};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = remote, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsConnectAuth(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = remote, .auth = auth, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port,
        .hostname = true, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsDialAuth(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host,
    uint16 port, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port,
        .hostname = true, .auth = auth, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = addresses, .dial = &tls->Dial, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptTlsDialAddressesAuth(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint endpoint = {.value = addresses, .dial = &tls->Dial, .auth = auth, .tls = &encrypted};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWsConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount)
{
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = remote, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWsDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount)
{
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = resolver, .dial = &ws->Dial, .host = host, .port = port,
        .hostname = true, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWsDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount)
{
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = addresses, .dial = &ws->Dial, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWsConnectUri(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview origin,
    const xhttpfield* headers, size_t fieldCount)
{
    const ClientWsInput websocket = {.options = ws, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint endpoint = {.value = resolver, .host = uri, .hostname = true, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWsConnectUriDirect(XL6XmqttReconnectAttempt* attempt, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview origin,
    const xhttpfield* headers, size_t fieldCount)
{
    const ClientWsInput websocket = {.options = ws, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint endpoint = {.host = uri, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWssConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = remote, .tls = &encrypted, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWssDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = resolver, .dial = &ws->Dial, .host = host, .port = port,
        .hostname = true, .tls = &encrypted, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWssDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput websocket = {.options = ws, .httpHost = authority, .target = target, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint endpoint = {.value = addresses, .dial = &ws->Dial, .tls = &encrypted, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWssConnectUri(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput websocket = {.options = ws, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint endpoint = {.value = resolver, .host = uri, .hostname = true, .tls = &encrypted,
        .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttReconnectAttemptWssConnectUriDirect(XL6XmqttReconnectAttempt* attempt, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput websocket = {.options = ws, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint endpoint = {.host = uri, .tls = &encrypted, .ws = &websocket};
    return reconnectFactoryConnect(attempt, &endpoint, config);
}

bool xl6XmqttClientTlsConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .tls = &input};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
}

bool xl6XmqttClientTlsConnectAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .auth = auth, .tls = &input};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
}

bool xl6XmqttClientTlsConnectSession(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsConnectSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .auth = auth, .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsConnectStore(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientTlsConnectStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = remote, .auth = auth, .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientTlsDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .tls = &input};
    bool connected = connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientTlsDialAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .auth = auth, .tls = &input};
    bool connected = connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientTlsDialSession(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsDialSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host,
    uint16 port, uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .auth = auth, .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsDialStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer,
    XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientTlsDialStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host,
    uint16 port, uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = resolver, .dial = &tls->Dial, .host = host, .port = port, .hostname = true,
        .auth = auth, .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientTlsDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will,
    xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .tls = &input};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
}

bool xl6XmqttClientTlsDialAddressesAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .auth = auth, .tls = &input};
    return connectTcp(client, engine, &target, affinity, config, packet, properties, will, notify, data, owner, NULL,
        NULL);
}

bool xl6XmqttClientTlsDialAddressesSession(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsDialAddressesSessionAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .auth = auth, .tls = &input};
    return connectSession(client, engine, &target, affinity, config, session, packet, properties, will, notify, data,
        owner);
}

bool xl6XmqttClientTlsDialAddressesStore(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientTlsDialAddressesStoreAuth(XL6XmqttClient* client, xvalue* engine, xvalue* addresses,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    XL6XmqttPacket* packet, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify,
    void* data, const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput input = {tls, context, identity, resume, serverName, verifyName};
    const ClientEndpoint target = {.value = addresses, .dial = &tls->Dial, .auth = auth, .tls = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

static bool connectWsClient(XL6XmqttClient* client, xvalue* engine, const ClientEndpoint* target, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6_ForeignView* session, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    if (session) return connectSession(client, engine, target, affinity, config, session, packet, properties,
        will, notify, data, owner);
    bool connected = connectTcp(client, engine, target, affinity, config, packet, properties, will, notify,
        data, owner, NULL, NULL);
    if (!client->native) releaseDependencies(client);
    return connected;
}

bool xl6XmqttClientWsConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = remote, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWsDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = resolver, .dial = &options->Dial, .host = host, .port = port,
        .hostname = true, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWsDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = addresses, .dial = &options->Dial, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWsConnectUri(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.value = resolver, .host = uri, .hostname = true, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWsConnectUriDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.host = uri, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWsConnectUriStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    XL6XmqttPacket* packet, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall,
    void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.value = resolver, .host = uri, .hostname = true, .ws = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientWsConnectUriStoreDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, XL6XmqttPacket* packet,
    XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData,
    const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner)
{
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.host = uri, .ws = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientWssConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = remote, .tls = &encrypted, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWssDial(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = resolver, .dial = &options->Dial, .host = host, .port = port,
        .hostname = true, .tls = &encrypted, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWssDialAddresses(XL6XmqttClient* client, xvalue* engine, xvalue* addresses, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview httpHost, XL6XmqttPacket* packet,
    XL6_ForeignView* session, xstrview httpTarget, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .httpHost = httpHost, .target = httpTarget, .origin = origin,
        .fields = headers, .fieldCount = fieldCount};
    const ClientEndpoint target = {.value = addresses, .dial = &options->Dial, .tls = &encrypted, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWssConnectUri(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName,
    XL6XmqttPacket* packet, XL6_ForeignView* session, xstrview origin, const xhttpfield* headers, size_t fieldCount,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.value = resolver, .host = uri, .hostname = true, .tls = &encrypted, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWssConnectUriDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6_ForeignView* session,
    xstrview origin, const xhttpfield* headers, size_t fieldCount, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.host = uri, .tls = &encrypted, .ws = &input};
    return connectWsClient(client, engine, &target, affinity, config, session, packet, properties, will, notify,
        data, owner);
}

bool xl6XmqttClientWssConnectUriStore(XL6XmqttClient* client, xvalue* engine, xvalue* resolver, xstrview uri,
    uint64 affinity, const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options,
    const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName, xstrview verifyName,
    XL6XmqttPacket* packet, XL6_ForeignView* session, XL6_ForeignView* writer, XL6XmqttStoreClock wall,
    void* clockData, const XL6XmqttClientCallbackOwner* clockOwner, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.value = resolver, .host = uri, .hostname = true, .tls = &encrypted, .ws = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

bool xl6XmqttClientWssConnectUriStoreDirect(XL6XmqttClient* client, xvalue* engine, xstrview uri, uint64 affinity,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* options, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6XmqttPacket* packet, XL6_ForeignView* session,
    XL6_ForeignView* writer, XL6XmqttStoreClock wall, void* clockData, const XL6XmqttClientCallbackOwner* clockOwner,
    xstrview origin, const xhttpfield* headers, size_t fieldCount, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xtlsidentity* identity, xtlsresume* resume)
{
    const ClientTlsInput encrypted = {tls, context, identity, resume, serverName, verifyName};
    const ClientWsInput input = {.options = options, .origin = origin, .fields = headers, .fieldCount = fieldCount,
        .fromUri = true};
    const ClientEndpoint target = {.host = uri, .tls = &encrypted, .ws = &input};
    return connectStore(client, engine, &target, affinity, config, session, writer, wall, clockData, clockOwner,
        packet, properties, will, notify, data, owner);
}

static bool attached(const XL6XmqttClient* client)
{
    return client->native || clientError("MQTT client has no connection");
}

int xl6XmqttClientWsInfo(XL6XmqttClient* client, xmqttclientwsconnectinfo* output)
{
    return attached(client) && xl6XmqttEventWsInfo(client->native, output);
}

int xl6XmqttEventWsInfo(xmqttclient* client, xmqttclientwsconnectinfo* output)
{
    xmqttclientwsconnectinfo info = {.Size = sizeof(info)};
    if (!xmqttClientWsConnectInfo(client, &info)) return 0;
    *output = info;
    return 1;
}

int xl6XmqttClientTlsResumeInfo(XL6XmqttClient* client, xmqttclienttlsresumeinfo* output)
{
    return attached(client) && xmqttClientTlsResumeInfo(client->native, output);
}

int xl6XmqttEventTlsResumeInfo(xmqttclient* client, xmqttclienttlsresumeinfo* output)
{
    return xmqttClientTlsResumeInfo(client, output);
}

int xl6XmqttEventTakeTlsResume(xmqttclient* client, xtlsresume** output)
{
    *output = NULL;
    xerror* prior = xrtTakeError();
    if (!xmqttClientTlsTakeResume(client, output) && xrtGetError()) {
        xrtErrorFree(prior);
        return -1;
    }
    if (prior) xrtSetErrorTake(prior);
    return 0;
}

int xl6XmqttClientTakeTlsResume(XL6XmqttClient* client, xtlsresume** output)
{
    return attached(client) ? xl6XmqttEventTakeTlsResume(client->native, output) : -1;
}

int xl6XmqttClientReady(XL6XmqttClient* client, xfuture** output)
{
    if (!attached(client)) return -1;
    *output = xmqttClientReady(client->native);
    return *output ? 0 : -1;
}

int xl6XmqttClientInfo(XL6XmqttClient* client, xmqttclientinfo* output)
{
    return attached(client) && xmqttClientInfo(client->native, output);
}

bool xl6XmqttClientAbort(XL6XmqttClient* client)
{
    return attached(client) && xmqttClientClose(client->native);
}

xwaitresult xl6XmqttClientPollRetired(XL6XmqttClient* client)
{
    return attached(client) ? xmqttClientPollRetired(client->native) : XWAIT_ERROR;
}

xwaitresult xl6XmqttClientWaitFor(XL6XmqttClient* client, int64 timeout)
{
    return attached(client) ? xmqttClientWaitFor(client->native, timeout) : XWAIT_ERROR;
}

int xl6XmqttEventInfo(xmqttclient* client, xmqttclientinfo* output) { return xmqttClientInfo(client, output); }

int xl6XmqttEventTake(xmqttclient* client, const xmqttmessage** output)
{
    xmqttmessage* message = NULL;
    (void)xmqttClientTakeMessage(client, &message);
    *output = message;
    return 0;
}

int xl6XmqttClientTake(XL6XmqttClient* client, const xmqttmessage** output)
{
    return attached(client) ? xl6XmqttEventTake(client->native, output) : -1;
}

int xl6XmqttEventTakeAuth(xmqttclient* client, xmqttauthticket** output)
{
    *output = NULL;
    (void)xmqttClientTakeAuth(client, output);
    return 0;
}

int xl6XmqttClientTakeAuth(XL6XmqttClient* client, xmqttauthticket** output)
{
    return attached(client) ? xl6XmqttEventTakeAuth(client->native, output) : -1;
}

_Static_assert((int)XMQTT_ADMISSION_ACCEPTED == (int)XMQTT_JWORK_ACCEPTED, "shared accepted Future");
_Static_assert((int)XMQTT_ADMISSION_ERROR == (int)XMQTT_JWORK_ERROR, "shared admission error");

xmqttclientadmission xl6XmqttClientSubmit(xmqttclient* client, XL6XmqttSubmit operation, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, XL6XmqttClientResult* result, int64 timeout)
{
    xerror* previous = xrtTakeError();
    xfuture* future = NULL;
    xmqttclientadmission status = XMQTT_ADMISSION_ERROR;
    if (!client) clientError("MQTT client has no connection");
    else if (!packet && !properties) status = operation(client, NULL, timeout, &future);
    else if (!packet) clientError("MQTT properties require a packet descriptor");
    else {
        XL6XmqttPacketLoan packetLoan;
        if (xl6XmqttPacketBorrowDescriptor(packet, &packetLoan)) {
            XL6XmqttPropertyLoans propertyLoans = {0};
            xmqttpacket prepared;
            const xmqttpacket* request = xl6XmqttWithProperties(packetLoan.descriptor, properties, NULL,
                &propertyLoans, &prepared);
            if (request) status = operation(client, request, timeout, &future);
            xl6XmqttEndPropertyLoans(&propertyLoans);
            xl6XmqttPacketEndDescriptor(packet);
        }
    }
    return (xmqttclientadmission)xl6XmqttCommitFinishAdmission(result, previous, (xmqttjournaladmission)status, future);
}

#define CLIENT_SUBMIT(Name) \
    xmqttclientadmission xl6XmqttClient##Name(XL6XmqttClient* client, XL6XmqttPacket* packet, \
        XL6XmqttProperties* properties, XL6XmqttClientResult* result, int64 timeout) \
    { return xl6XmqttClientSubmit(client->native, xmqttClient##Name, packet, properties, result, timeout); }

#define EVENT_SUBMIT(Name) \
    xmqttclientadmission xl6XmqttEvent##Name(xmqttclient* client, XL6XmqttPacket* packet, \
        XL6XmqttProperties* properties, XL6XmqttClientResult* result, int64 timeout) \
    { return xl6XmqttClientSubmit(client, xmqttClient##Name##Async, packet, properties, result, timeout); }

CLIENT_SUBMIT(Publish)
CLIENT_SUBMIT(PublishAsync)
CLIENT_SUBMIT(Subscribe)
CLIENT_SUBMIT(SubscribeAsync)
CLIENT_SUBMIT(Unsubscribe)
CLIENT_SUBMIT(UnsubscribeAsync)
CLIENT_SUBMIT(Disconnect)
CLIENT_SUBMIT(DisconnectAsync)
CLIENT_SUBMIT(Reauthenticate)
CLIENT_SUBMIT(ReauthenticateAsync)
EVENT_SUBMIT(Publish)
EVENT_SUBMIT(Subscribe)
EVENT_SUBMIT(Unsubscribe)
EVENT_SUBMIT(Disconnect)
EVENT_SUBMIT(Reauthenticate)
