#include "tcp_client_reference.h"

static xnetengine* engine;
static xnetaddr endpoint;
static xmqttclient* client;
static xfuture* result;

bool xmqttBenchTcpStart(uint16 port)
{
    xnetengineconfig config;
    xrtNetEngineConfigInit(&config);
    config.Workers = 1;
    if (!xrtNetAddrParse(&endpoint, "127.0.0.1", port)) return false;
    engine = xrtNetEngineCreate(&config);
    return engine && xrtNetEngineStart(engine);
}

bool xmqttBenchTcpConnect(void)
{
    xmqttclientconfig config;
    xmqttClientConfigInit(&config);
    const xmqttpacket packet = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("tcp-bench")}};
    return xmqttClientConnect(engine, &endpoint, 0, &config, &packet, &client);
}

bool xmqttBenchTcpReady(void)
{
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* handshake = xrtFutureWaitFor(ready, 5000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool accepted = handshake && handshake->Status == XMQTT_STATUS_OK;
    xrtFutureDestroy(ready);
    return accepted;
}

bool xmqttBenchTcpInfo(int count)
{
    for (int index = 0; index < count; ++index) {
        xmqttclientinfo info;
        if (!xmqttClientInfo(client, &info) || info.State != XMQTT_CLIENT_OPEN || !info.Ready) return false;
    }
    return true;
}

bool xmqttBenchTcpPublish(int count)
{
    const xmqttpacket packet = {.Type = XMQTT_PACKET_PUBLISH,
        .Body.Publish = {.Topic = XRT_STR_LITERAL("t"), .Payload = XRT_BYTES_LITERAL("x\0")}};
    for (int index = 0; index < count; ++index) {
        xfuture* next = NULL;
        if (xmqttClientPublishAsync(client, &packet, 5000, &next) != XMQTT_ADMISSION_ACCEPTED) return false;
        xrtFutureDestroy(result);
        result = next;
        const xmqttwriteresult* sent = xrtFutureWaitFor(result, 5000) == XWAIT_OK ? xrtFutureValue(result) : NULL;
        if (!sent || sent->Status != XMQTT_STATUS_OK || sent->AcceptedBytes != 8) return false;
    }
    return true;
}

bool xmqttBenchTcpRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 5000) != XWAIT_OK || !xmqttClientDestroy(client))
        return false;
    xrtFutureDestroy(result);
    result = NULL;
    client = NULL;
    return true;
}

bool xmqttBenchTcpStop(void)
{
    if (!xrtNetEngineDestroy(engine)) return false;
    engine = NULL;
    return true;
}
