#include "xlang_xmqtt_client.h"
#include "xmqtt_session_internal.h"
#include "xmqtt_store_writer_internal.h"
#include "xmqtt_worker_internal.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>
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

typedef struct ClientEndpoint {
    xvalue* value;
    const xmqttclientdialconfig* dial;
    xstrview host;
    uint16 port;
    bool hostname;
    const xmqttauthconfig* auth;
} ClientEndpoint;

static bool clientError(cstr message)
{
    xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.client", 1, message);
    return false;
}

_Static_assert(offsetof(XL6XmqttClientConfig, CloseTimeout) == offsetof(xmqttclientconfig, Notify),
    "scalar MQTT client config prefix");

int xl6XmqttClientDefaults(XL6XmqttClientConfig* output)
{
    xmqttclientconfig native;
    if (!xmqttClientConfigInit(&native)) return 0;
    memcpy(output, &native, offsetof(xmqttclientconfig, Notify));
    output->CloseTimeout = native.CloseTimeout;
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

int xl6XmqttClientAllocate(XL6XmqttClient** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttClientRollback(XL6XmqttClient* client) { xrtFree(client); }

static bool holdCallback(XL6XmqttClientCallbackOwner* slot, const XL6XmqttClientCallbackOwner* owner)
{
    if (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop)
        return clientError("MQTT connection requires a retained callback");
    if (!owner->Hold(owner->reference.Data)) return false;
    *slot = *owner;
    return true;
}

static void dropCallback(XL6XmqttClientCallbackOwner* slot)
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
    dropCallback(&client->clockOwner);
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
    dropCallback(&client->owner);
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

static bool borrowHandle(xvalue* value, const XL6_NativeHandlePolicyV1* policy, XL6_NativeHandleAccessV1* access)
{
    xvalue* handle = xrtValueObjectGet(value, (xstrview){"handle", sizeof("handle") - 1});
    return xl6NativeHandleAccessBeginV1(handle, policy, XL6_NATIVE_HANDLE_ACCESS_CALL_V1, access);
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

static bool connectTcp(XL6XmqttClient* client, xvalue* engine, const ClientEndpoint* target, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner,
    xmqttsession* session, const xmqttclientstoreconfig* store)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    XL6_NativeHandleAccessV1 engineAccess = {0}, addressAccess = {0};
    if (!borrowHandle(engine, xl6NetEngineHandlePolicyV1Get(), &engineAccess)) return false;
    const XL6_NativeHandlePolicyV1* policy = target->hostname ? xl6NetResolverHandlePolicyV1Get() :
        target->dial ? xl6NetAddressListHandlePolicyV1Get() : xl6NetAddressHandlePolicyV1Get();
    if (!borrowHandle(target->value, policy, &addressAccess)) {
        (void)xl6NativeHandleAccessEndV1(&engineAccess);
        return false;
    }
    XL6_ExecutionScopeV1 scope = {0}, resolverScope = {0};
    XL6XmqttPacketLoan packetLoan;
    XL6XmqttPropertyLoans propertyLoans = {0};
    bool connected = false;
    bool entered = xl6ExecutionResourceEnterV1(engineAccess.raw, true, &scope);
    if (entered && !scope.engine) clientError("MQTT connection requires a running NetEngine");
    bool targetReady = !target->hostname;
    if (entered && scope.engine && target->hostname &&
        xl6ExecutionResourceEnterV1(addressAccess.raw, true, &resolverScope)) {
        if (resolverScope.resolver) {
            client->resolverOwner = xl6ExecutionResourceRetainV1(addressAccess.raw);
            targetReady = client->resolverOwner != NULL;
        } else clientError("MQTT hostname dialing requires an open NetResolver");
    }
    if (entered && scope.engine && targetReady && xl6XmqttPacketBorrowDescriptor(packet, &packetLoan)) {
        xmqttpacket prepared;
        const xmqttpacket* request = xl6XmqttWithProperties(packetLoan.descriptor, properties, will, &propertyLoans,
            &prepared);
        if (request && (!notify || holdCallback(&client->owner, owner))) {
            xmqttclientconfig options;
            memcpy(&options, config, offsetof(xmqttclientconfig, Notify));
            options.CloseTimeout = config->CloseTimeout;
            options.Notify = notify;
            options.User = data;
            connected = submitConnect(target, addressAccess.raw, resolverScope.resolver, scope.engine, affinity,
                &options, session, store, request, &client->native);
            if (!connected) dropCallback(&client->owner);
        }
        xl6XmqttEndPropertyLoans(&propertyLoans);
        xl6XmqttPacketEndDescriptor(packet);
    }
    if (resolverScope.resource) xl6ExecutionResourceLeaveV1(&resolverScope);
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    bool addressEnded = xl6NativeHandleAccessEndV1(&addressAccess);
    bool engineEnded = xl6NativeHandleAccessEndV1(&engineAccess);
    return connected && addressEnded && engineEnded;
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
    int64 milliseconds = client->clock(client->clockData);
    if (milliseconds < 0) return false;
    *output = (uint64)milliseconds;
    return true;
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
            if (holdCallback(&client->clockOwner, clockOwner)) {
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
    const ClientEndpoint target = {resolver, dial, host, port, true, NULL};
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
    const ClientEndpoint target = {resolver, dial, host, port, true, NULL};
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
    const ClientEndpoint target = {resolver, dial, host, port, true, NULL};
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
    const ClientEndpoint target = {resolver, dial, host, port, true, auth};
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
    const ClientEndpoint target = {resolver, dial, host, port, true, auth};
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
    const ClientEndpoint target = {resolver, dial, host, port, true, auth};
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

static bool attached(const XL6XmqttClient* client)
{
    return client->native || clientError("MQTT client has no connection");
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

typedef xmqttclientadmission (*Submit)(xmqttclient*, const xmqttpacket*, int64, xfuture**);

static xmqttclientadmission submit(xmqttclient* client, Submit operation, XL6XmqttPacket* packet,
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
    { return submit(client->native, xmqttClient##Name, packet, properties, result, timeout); }

#define EVENT_SUBMIT(Name) \
    xmqttclientadmission xl6XmqttEvent##Name(xmqttclient* client, XL6XmqttPacket* packet, \
        XL6XmqttProperties* properties, XL6XmqttClientResult* result, int64 timeout) \
    { return submit(client, xmqttClient##Name##Async, packet, properties, result, timeout); }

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
