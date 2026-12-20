#include "../native/xmqtt_client_internal.h"
#include <__xl_runtime/xl6_foreign_resource.h>

typedef struct WsTransfer {
    xmqttclientconfig config;
    xmqttclientwsconfig websocket;
    const xmqttpacket* connect;
    xmqttclient** output;
} WsTransfer;

static bool attachTcp(xnetstream* stream, xnetbuf* pending, void* data)
{
    WsTransfer* call = data;
    return xmqttClientWsAttachTcp(stream, pending, &call->config, &call->websocket, call->connect, call->output);
}

static bool attachTls(xtlsstream* stream, xnetbuf* pending, void* data)
{
    WsTransfer* call = data;
    return xmqttClientWsAttachTls(stream, pending, &call->config, &call->websocket, call->connect, call->output);
}

static bool attachWs(XL6XmqttClient* client, xvalue* transport, xvalue* buffer, const XL6XmqttClientConfig* config,
    const XL6XmqttWsAttachOptions* options, XL6XmqttPacket* packet, XL6_ForeignView* sessionView,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data,
    const XL6XmqttClientCallbackOwner* owner, XL6_ForeignTcpConsumerV1 tcp, XL6_ForeignTlsConsumerV1 tls)
{
    if (client->native) {
        xrtSetErrorInfo(XERR_STATE, "xlang.xmqtt.client", 1, "MQTT client already owns a connection");
        return false;
    }
    xmqttsession* session = sessionView ? xl6XmqttClaimSession(client, sessionView) : NULL;
    XL6XmqttPacketLoan loan;
    bool accepted = false;
    if ((!sessionView || session) && xl6XmqttPacketBorrowDescriptor(packet, &loan)) {
        XL6XmqttPropertyLoans loans = {0};
        xmqttpacket prepared;
        const xmqttpacket* request = xl6XmqttWithProperties(loan.descriptor, properties, will, &loans, &prepared);
        if (request && (!notify || xl6XmqttHoldCallback(&client->owner, owner))) {
            WsTransfer call = {
                .websocket = xl6XmqttWsSettings(&options->WebSocket, session, options->EnhancedAuth ? &options->Auth : NULL),
                .connect = request, .output = &client->native
            };
            xl6XmqttApplyClientConfig(&call.config, config);
            call.config.Notify = notify;
            call.config.User = data;
            xvalue* stream = xrtValueObjectGet(transport, XRT_STR_LITERAL("handle"));
            xvalue* pending = xrtValueObjectGet(buffer, XRT_STR_LITERAL("handle"));
            accepted = tls ? xl6ForeignTlsHandoffV1(stream, pending, tls, &call)
                           : xl6ForeignTcpHandoffV1(stream, pending, tcp, &call);
            if (!accepted) xl6XmqttDropCallback(&client->owner);
        }
        xl6XmqttEndPropertyLoans(&loans);
        xl6XmqttPacketEndDescriptor(packet);
    }
    if (!accepted && sessionView) xl6XmqttReleaseDependencies(client);
    return accepted;
}

#define XMQTT_ATTACH(name, tcp, tls) \
    bool name(XL6XmqttClient* client, xvalue* transport, xvalue* buffer, const XL6XmqttClientConfig* config, \
        const XL6XmqttWsAttachOptions* options, XL6XmqttPacket* packet, XL6_ForeignView* sessionView, \
        XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttclientnotify notify, void* data, \
        const XL6XmqttClientCallbackOwner* owner) \
    { \
        return attachWs(client, transport, buffer, config, options, packet, sessionView, properties, will, notify, data, \
            owner, tcp, tls); \
    }

XMQTT_ATTACH(xl6XmqttAttachWsTcp, attachTcp, NULL)
XMQTT_ATTACH(xl6XmqttAttachWsTls, NULL, attachTls)
#undef XMQTT_ATTACH
