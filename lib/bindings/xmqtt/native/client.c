#include "xlang_xmqtt_client.h"
#include "xmqtt_worker_internal.h"
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <string.h>

struct XL6XmqttClient {
    bool active;
    xmqttclient* native;
    XL6XmqttClientCallbackOwner owner;
};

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

int xl6XmqttClientAllocate(XL6XmqttClient** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6XmqttClientRollback(XL6XmqttClient* client) { xrtFree(client); }

static void dropNotify(XL6XmqttClient* client)
{
    if (!client->owner.reference.Data) return;
    XL6XmqttClientCallbackOwner owner = client->owner;
    client->owner = (XL6XmqttClientCallbackOwner){0};
    xerror* previous = xrtTakeError();
    (void)owner.Drop(owner.reference.Data);
    if (previous) xrtSetErrorTake(previous);
}

static bool destroy(void* raw)
{
    XL6XmqttClient* client = raw;
    if (!xmqttClientDestroy(client->native)) return false;
    dropNotify(client);
    xl6XmqttClientRollback(client);
    return true;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttClient* client = raw;
    return !client->native && !client->owner.reference.Data;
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

bool xl6XmqttClientConnect(XL6XmqttClient* client, xvalue* engine, xvalue* remote, uint64 affinity,
    const XL6XmqttClientConfig* config, XL6XmqttPacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttclientnotify notify, void* data, const XL6XmqttClientCallbackOwner* owner)
{
    if (client->native) return clientError("MQTT client already owns a connection");
    if (notify && (!owner || !owner->reference.Data || !owner->Hold || !owner->Drop))
        return clientError("MQTT notification requires a retained callback");
    XL6_NativeHandleAccessV1 engineAccess = {0}, addressAccess = {0};
    if (!borrowHandle(engine, xl6NetEngineHandlePolicyV1Get(), &engineAccess)) return false;
    if (!borrowHandle(remote, xl6NetAddressHandlePolicyV1Get(), &addressAccess)) {
        (void)xl6NativeHandleAccessEndV1(&engineAccess);
        return false;
    }
    XL6_ExecutionScopeV1 scope = {0};
    XL6XmqttPacketLoan packetLoan;
    XL6XmqttPropertyLoans propertyLoans = {0};
    bool connected = false;
    bool entered = xl6ExecutionResourceEnterV1(engineAccess.raw, true, &scope);
    if (entered && !scope.engine) clientError("MQTT connection requires a running NetEngine");
    if (entered && scope.engine && xl6XmqttPacketBorrowDescriptor(packet, &packetLoan)) {
        xmqttpacket prepared;
        const xmqttpacket* request = xl6XmqttWithProperties(packetLoan.descriptor, properties, will, &propertyLoans,
            &prepared);
        if (request && (!notify || owner->Hold(owner->reference.Data))) {
            if (notify) client->owner = *owner;
            xmqttclientconfig options;
            memcpy(&options, config, offsetof(xmqttclientconfig, Notify));
            options.CloseTimeout = config->CloseTimeout;
            options.Notify = notify;
            options.User = data;
            connected = xmqttClientConnect(scope.engine, addressAccess.raw, affinity, &options, request, &client->native);
            if (!connected) dropNotify(client);
        }
        xl6XmqttEndPropertyLoans(&propertyLoans);
        xl6XmqttPacketEndDescriptor(packet);
    }
    if (entered) xl6ExecutionResourceLeaveV1(&scope);
    bool addressEnded = xl6NativeHandleAccessEndV1(&addressAccess);
    bool engineEnded = xl6NativeHandleAccessEndV1(&engineAccess);
    return connected && addressEnded && engineEnded;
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
EVENT_SUBMIT(Publish)
EVENT_SUBMIT(Subscribe)
EVENT_SUBMIT(Unsubscribe)
EVENT_SUBMIT(Disconnect)
