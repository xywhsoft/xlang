#include "negotiation_reference.h"

static const xmqttproperty caps[] = {
    {XMQTT_PROPERTY_MAXIMUM_QOS, XMQTT_PROPERTY_BYTE, {.Number = 1}},
    {XMQTT_PROPERTY_SERVER_KEEP_ALIVE, XMQTT_PROPERTY_UINT16, {.Number = 30}},
    {XMQTT_PROPERTY_RECEIVE_MAXIMUM, XMQTT_PROPERTY_UINT16, {.Number = 4}},
    {XMQTT_PROPERTY_SERVER_REFERENCE, XMQTT_PROPERTY_STRING, {.Text = {"edge", 4}}},
    {XMQTT_PROPERTY_AUTH_METHOD, XMQTT_PROPERTY_STRING, {.Text = {"method", 6}}}
};

static const xmqttproperty method = {XMQTT_PROPERTY_AUTH_METHOD, XMQTT_PROPERTY_STRING, {.Text = {"method", 6}}};
static const xmqttpacket request = {.Type = XMQTT_PACKET_CONNECT,
    .Body.Connect = {.CleanStart = true, .KeepAlive = 60, .ClientId = {"node", 4}}};
static const xmqttpacket response = {.Type = XMQTT_PACKET_CONNACK, .Properties = {caps, 4}};

int64 xmqttNegotiationBenchApply(int count, bool withAuthentication)
{
    xmqttpacket connect = request, connack = response;
    if (withAuthentication) {
        connect.Properties = (xmqttpropertylist){&method, 1};
        connack.Properties.Count = 5;
    }
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        xmqttnegotiated peer;
        xmqttnegotiationissue issue;
        xmqttnegotiationstatus status = xmqttNegotiate(&connect, &connack, NULL, &peer, &issue);
        passed += status == XMQTT_NEGOTIATION_DONE && issue.Error == XMQTT_NEGOTIATION_OK;
    }
    return passed;
}

int64 xmqttNegotiationBenchCheck(int count)
{
    static const xmqttnegotiated peer = {.Size = sizeof(xmqttnegotiated), .Version = XMQTT_VERSION_5,
        .Accepted = true, .MaximumQos = 1, .KeepAlive = 30, .SendReceiveMaximum = 4, .ReceiveMaximum = UINT16_MAX,
        .RetainAvailable = true, .WildcardAvailable = true, .SharedAvailable = true, .SubscriptionIdsAvailable = true,
        .SendPacketBytes = XMQTT_PACKET_MAX_BYTES, .ReceivePacketBytes = XMQTT_PACKET_MAX_BYTES,
        .ClientId = {"node", 4}, .ServerReference = {"edge", 4}};
    static const xmqttpacket publish = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2, .Identifier = 1,
        .Body.Publish.Topic = {"sensor", 6}};
    int64 passed = 0;
    for (int i = 0; i < count; ++i) {
        size_t bytes;
        xmqttnegotiationissue issue;
        xmqttnegotiationstatus status = xmqttNegotiatedPacketCheck(&peer, &publish, NULL, &bytes, &issue);
        passed += status == XMQTT_NEGOTIATION_DONE && bytes == 13;
    }
    return passed;
}
