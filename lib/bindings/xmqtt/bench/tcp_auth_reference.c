#include "tcp_auth_reference.h"
#include <string.h>

static xnetengine* engine;
static xnetaddr target;
static xmqttclient* client;
static xfuture* exchange;

static const xmqttproperty fields[] = {
    {.Id = XMQTT_PROPERTY_AUTH_METHOD, .Type = XMQTT_PROPERTY_STRING, .Value.Text = XRT_STR_LITERAL("lab")},
    {.Id = XMQTT_PROPERTY_AUTH_DATA, .Type = XMQTT_PROPERTY_BINARY, .Value.Binary = XRT_BYTES_LITERAL("reply")},
};

bool xmqttBenchAuthStart(uint16 port)
{
    if (!xrtNetAddrLoopback(&target, XNET_FAMILY_IPV4, port)) return false;
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 1;
    engine = xrtNetEngineCreate(&options);
    return engine && xrtNetEngineStart(engine);
}

bool xmqttBenchAuthConnect(void)
{
    xmqttclientconfig config;
    xmqttauthconfig auth;
    const xmqttpacket opening = {.Type = XMQTT_PACKET_CONNECT, .Properties = {fields, 2},
        .Body.Connect = {.ClientId = XRT_STR_LITERAL("auth-bench"), .CleanStart = true}};
    return xmqttClientConfigInit(&config) && xmqttAuthConfigInit(&auth) &&
        xmqttClientConnectAuth(engine, &target, 0, &config, &auth, &opening, &client);
}

static xmqttauthticket* ticket(void)
{
    double deadline = xrtTimer() + 5.0;
    xmqttauthticket* ready = NULL;
    while (!xmqttClientTakeAuth(client, &ready)) {
        if (xrtTimer() >= deadline) return NULL;
        xrtSleep(1);
    }
    return ready;
}

static bool proof(xmqttauthticket* value, xmqttauthphase phase, const char* expected)
{
    if (xmqttAuthPhase(value) != phase) return false;
    const xmqttmessage* message = xmqttAuthMessage(value);
    if (!xmqttMessageRetain(message)) return false;
    const xmqttpacket* packet = xmqttMessagePacket(message);
    bool ok = packet->Properties.Count == 2 && packet->Properties.Data[0].Id == XMQTT_PROPERTY_AUTH_METHOD &&
        packet->Properties.Data[0].Value.Text.Size == 3 &&
        !memcmp(packet->Properties.Data[0].Value.Text.Data, "lab", 3) &&
        packet->Properties.Data[1].Id == XMQTT_PROPERTY_AUTH_DATA &&
        packet->Properties.Data[1].Value.Binary.Size == 5 &&
        !memcmp(packet->Properties.Data[1].Value.Binary.Data, expected, 5);
    xmqttMessageRelease(message);
    return ok;
}

bool xmqttBenchAuthRespond(void)
{
    xmqttauthticket* value = ticket();
    const xmqttpacket response = {.Type = XMQTT_PACKET_AUTH, .Reason = 0x18, .Properties = {fields, 2}};
    bool ok = value && proof(value, XMQTT_AUTH_CHALLENGE, "token") &&
        xmqttAuthRespond(value, &response) == XMQTT_ADMISSION_ACCEPTED;
    xmqttAuthRelease(value);
    return ok;
}

static bool accept(xmqttauthphase phase)
{
    xmqttauthticket* value = ticket();
    bool ok = value && proof(value, phase, "proof") && xmqttAuthComplete(value, true) == XMQTT_ADMISSION_ACCEPTED;
    xmqttAuthRelease(value);
    return ok;
}

bool xmqttBenchAuthReady(void)
{
    if (!accept(XMQTT_AUTH_VERIFY_CONNECT)) return false;
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* result = xrtFutureWaitFor(ready, 5000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool ok = result && result->Status == XMQTT_STATUS_OK;
    xrtFutureDestroy(ready);
    return ok;
}

bool xmqttBenchAuthReauthenticate(void)
{
    const xmqttpacket request = {.Type = XMQTT_PACKET_AUTH, .Reason = 0x19, .Properties = {fields, 2}};
    xfuture* next = NULL;
    if (xmqttClientReauthenticateAsync(client, &request, 5000, &next) != XMQTT_ADMISSION_ACCEPTED) return false;
    xrtFutureDestroy(exchange);
    exchange = next;
    return true;
}

bool xmqttBenchAuthVerifyReauthentication(void)
{
    if (!accept(XMQTT_AUTH_VERIFY_REAUTH) || xrtFutureWaitFor(exchange, 5000) != XWAIT_OK) return false;
    const xmqttauthresult* result = xrtFutureValue(exchange);
    return result && result->Status == XMQTT_STATUS_OK && result->Final && result->AcceptedBytes == 18;
}

bool xmqttBenchAuthRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 5000) != XWAIT_OK || !xmqttClientDestroy(client)) return false;
    xrtFutureDestroy(exchange);
    exchange = NULL;
    client = NULL;
    return true;
}

bool xmqttBenchAuthStop(void) { return xrtNetEngineDestroy(engine); }
