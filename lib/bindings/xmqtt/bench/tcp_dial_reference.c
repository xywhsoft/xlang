#include "tcp_dial_reference.h"

static xnetengine* engine;
static xnetresolver* resolver;
static xnetaddrlist* endpoints;
static xmqttclient* client;
static const xmqttpacket opening = {.Type = XMQTT_PACKET_CONNECT,
    .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("dial-bench")}};

bool xmqttBenchDialStart(void)
{
    xnetengineconfig config;
    xrtNetEngineConfigInit(&config);
    config.Workers = 1;
    engine = xrtNetEngineCreate(&config);
    return engine && xrtNetEngineStart(engine);
}

static bool policy(xmqttclientconfig* config, xmqttclientdialconfig* dial)
{
    if (!xmqttClientConfigInit(config) || !xmqttClientDialConfigInit(dial)) return false;
    dial->Family = XNET_FAMILY_IPV4;
    dial->MaxAttempts = 2;
    dial->FallbackDelay = 1;
    return true;
}

bool xmqttBenchDialHost(uint16 port)
{
    xmqttclientconfig config;
    xmqttclientdialconfig dial;
    resolver = xrtNetResolverCreate(NULL);
    return resolver && policy(&config, &dial) && xmqttClientDial(engine, resolver, XRT_STR_LITERAL("localhost"), port,
        0, &config, &dial, &opening, &client);
}

bool xmqttBenchDialEndpoints(uint16 rejected, uint16 broker)
{
    xmqttclientconfig config;
    xmqttclientdialconfig dial;
    xnetaddr input[2];
    if (!xrtNetAddrLoopback(input, XNET_FAMILY_IPV4, rejected) ||
        !xrtNetAddrLoopback(input + 1, XNET_FAMILY_IPV4, broker)) return false;
    endpoints = xrtNetAddrListCreate(input, 2);
    return endpoints && policy(&config, &dial) &&
        xmqttClientDialAddresses(engine, endpoints, 0, &config, &dial, &opening, &client);
}

bool xmqttBenchDialReady(void)
{
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* outcome = xrtFutureWaitFor(ready, 5000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool ok = outcome && outcome->Status == XMQTT_STATUS_OK && outcome->Connack != NULL;
    xrtFutureDestroy(ready);
    return ok;
}

bool xmqttBenchDialRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 5000) != XWAIT_OK || !xmqttClientDestroy(client))
        return false;
    client = NULL;
    return true;
}

bool xmqttBenchDialStop(void)
{
    if (resolver && !xrtNetResolverDestroy(resolver)) return false;
    resolver = NULL;
    xrtNetAddrListDestroy(endpoints);
    endpoints = NULL;
    return xrtNetEngineDestroy(engine);
}
