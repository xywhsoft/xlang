#include "tcp_tls_reference.h"
#include <xl_foreign_net.h>

static xnetengine* engine;
static xnetaddr endpoint;
static xmqttclient* client;
static xfuture* result;
static xmqttclientconfig config;
static xmqttclienttlsconfig tls;
static xtlscontext* parameters;
static xtlsverifier* verifier;

/* Both arms use the same native verifier, time policy and TLS parameters. */
static bool prepareTls(xnetengine* borrowed, const xtlsclientconfig* options, void* unused)
{
    (void)borrowed;
    (void)unused;
    if (!options || !options->Verifier || options->ProtocolCount || options->Resume) return false;
    parameters = options->Context ? xrtTlsContextRetain(options->Context) : NULL;
    verifier = xrtTlsVerifierRetain(options->Verifier);
    if ((options->Context && !parameters) || !verifier) return false;
    tls.Session = *options;
    tls.Session.Context = parameters;
    tls.Session.Verifier = verifier;
    tls.Session.ServerName = XRT_STR_LITERAL("localhost");
    return true;
}

bool xmqttBenchTlsPrepare(xvalue* languageEngine, xvalue* context, uint16 port)
{
    const xstrview handle = XRT_STR_LITERAL("handle");
    xnetengineconfig options;
    xrtNetEngineConfigInit(&options);
    options.Workers = 1;
    if (!xrtNetAddrLoopback(&endpoint, XNET_FAMILY_IPV4, port) || !xmqttClientConfigInit(&config) ||
        !xmqttClientTlsConfigInit(&tls) || !xl6ForeignNetClientVisitV1(xrtValueObjectGet(languageEngine, handle),
            xrtValueObjectGet(context, handle), prepareTls, NULL)) return false;
    engine = xrtNetEngineCreate(&options);
    return engine && xrtNetEngineStart(engine);
}

bool xmqttBenchTlsConnect(void)
{
    const xmqttpacket request = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("tls-bench")}};
    return xmqttClientTlsConnect(engine, &endpoint, 0, &config, &tls, &request, &client);
}

bool xmqttBenchTlsReady(void)
{
    xfuture* ready = xmqttClientReady(client);
    if (!ready) return false;
    const xmqttreadyresult* state = xrtFutureWaitFor(ready, 10000) == XWAIT_OK ? xrtFutureValue(ready) : NULL;
    bool accepted = state && state->Status == XMQTT_STATUS_OK;
    xrtFutureDestroy(ready);
    return accepted;
}

bool xmqttBenchTlsPublish(uint16 identifier)
{
    const xmqttpacket request = {.Type = XMQTT_PACKET_PUBLISH, .Flags = 2, .Identifier = identifier,
        .Body.Publish = {.Topic = XRT_STR_LITERAL("tea"), .Payload = XRT_BYTES_LITERAL("stock")}};
    xfuture* next = NULL;
    if (xmqttClientPublishAsync(client, &request, 10000, &next) != XMQTT_ADMISSION_ACCEPTED) return false;
    xrtFutureDestroy(result);
    result = next;
    return true;
}

bool xmqttBenchTlsPublished(uint16 identifier)
{
    const xmqttwriteresult* sent = xrtFutureWaitFor(result, 10000) == XWAIT_OK ? xrtFutureValue(result) : NULL;
    return sent && sent->Status == XMQTT_STATUS_OK && sent->Delivery == XMQTT_PEER_ACCEPTED &&
        sent->Identifier == identifier;
}

bool xmqttBenchTlsRetire(void)
{
    if (!xmqttClientClose(client) || xmqttClientWaitFor(client, 10000) != XWAIT_OK || !xmqttClientDestroy(client))
        return false;
    xrtFutureDestroy(result);
    result = NULL;
    client = NULL;
    return true;
}

bool xmqttBenchTlsStop(void)
{
    xrtTlsContextRelease(parameters);
    xrtTlsVerifierRelease(verifier);
    return xrtNetEngineDestroy(engine);
}
