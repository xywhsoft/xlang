#include "tcp_ws_reference.h"
#include <stdio.h>

static xnetengine* engine;
static xmqttclient* client;
static xfuture* result;
static xmqttclientconfig config;
static xmqttclientwsconnectconfig ws;
static char uri[64];
static xstrview address;

static const xhttpfield headers[] = {
    {XRT_STR_LITERAL("X-Mqtt-Probe"), XRT_STR_LITERAL("bench")}
};

bool xmqttBenchWsPrepare(uint16 port)
{
    int length = snprintf(uri, sizeof(uri), "ws://127.0.0.1:%u/mqtt?size=tea", (unsigned)port);
    if (length < 1 || (size_t)length >= sizeof(uri) || !xmqttClientConfigInit(&config) ||
        !xmqttClientWsConnectConfigInit(&ws)) return false;
    address = (xstrview){uri, (size_t)length};
    ws.Fields = headers;
    ws.FieldCount = sizeof(headers) / sizeof(headers[0]);
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 1;
    engine = xrtNetEngineCreate(&options);
    return engine && xrtNetEngineStart(engine);
}

bool xmqttBenchWsConnect(void)
{
    const xmqttpacket request = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("ws-bench")}};
    return xmqttClientWsConnectUri(engine, NULL, address, 0, &config, &ws, &request, &client);
}

bool xmqttBenchWsReady(void)
{
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* state = xrtFutureWaitFor(ready, 10000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool accepted = state && state->Status == XMQTT_STATUS_OK;
    xrtFutureDestroy(ready);
    return accepted;
}

bool xmqttBenchWsPublish(uint16 identifier)
{
    const xmqttpacket request = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2, .Identifier = identifier,
        .Body.Publish = {.Topic = XRT_STR_LITERAL("tea"), .Payload = XRT_BYTES_LITERAL("stock")}};
    xfuture* next = NULL;
    if (xmqttClientPublishAsync(client, &request, 10000, &next) != XMQTT_ADMISSION_ACCEPTED) return false;
    xrtFutureDestroy(result);
    result = next;
    return true;
}

bool xmqttBenchWsPublished(uint16 identifier)
{
    const xmqttwriteresult* sent = xrtFutureWaitFor(result, 10000) == XWAIT_OK ? xrtFutureValue(result) : NULL;
    return sent && sent->Status == XMQTT_STATUS_OK && sent->Delivery == XMQTT_PEER_ACCEPTED &&
        sent->Identifier == identifier;
}

bool xmqttBenchWsRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 10000) != XWAIT_OK || !xmqttClientDestroy(client))
        return false;
    xrtFutureDestroy(result);
    result = NULL;
    client = NULL;
    return true;
}

bool xmqttBenchWsStop(void)
{
    return xrtNetEngineDestroy(engine);
}
