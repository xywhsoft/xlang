#include "tcp_reconnect_reference.h"

static xnetengine* engine;
static xtaskpool* pool;
static xnetaddr endpoint;
static xmqttreconnect* controller;
static xmqttreconnectconfig options;

static xmqttclientstatus numeric(xnetengine* scope, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttpacket* packet, void* data, xmqttclient** output)
{
    return xmqttClientConnectSession(scope, data, affinity, config, session, packet, output)
        ? XMQTT_STATUS_OK : XMQTT_STATUS_INITIALIZATION;
}

bool xmqttBenchReconnectPrepare(uint16 port)
{
    if (!xrtNetAddrLoopback(&endpoint, XNET_FAMILY_IPV4, port) || !xmqttReconnectConfigInit(&options)) return false;
    options.InitialDelay = 2;
    options.MaxDelay = 10;
    options.JitterPermille = 0;
    options.Factory = numeric;
    options.FactoryData = &endpoint;
    xnetengineconfig net;
    xrtNetEngineConfigInit(&net);
    net.Workers = 1;
    engine = xrtNetEngineCreate(&net);
    if (!engine || !xrtNetEngineStart(engine)) return false;
    const xtaskpoolconfig cleanup = {1, 8, 0};
    pool = xrtTaskPoolCreate(&cleanup);
    return pool != NULL;
}

bool xmqttBenchReconnectStart(void)
{
    const xmqttpacket packet = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("reconnect-bench")}};
    return xmqttReconnectCreate(engine, pool, 0, &options, &packet, &controller);
}

bool xmqttBenchReconnectOnline(uint64 generation)
{
    double deadline = xrtTimer() + 10.0;
    while (xrtTimer() < deadline) {
        xmqttreconnectinfo info;
        if (!xmqttReconnectInfo(controller, &info)) return false;
        if (info.State == XMQTT_RECONNECT_ONLINE && info.Generation == generation) return true;
        xrtSleep(1);
    }
    return false;
}

bool xmqttBenchReconnectLease(int count, uint64 generation)
{
    xmqttclientlease lease = {0};
    for (int index = 0; index < count; ++index) {
        if (!xmqttReconnectAcquire(controller, &lease)) return false;
        bool matches = lease.Generation == generation;
        if (!xmqttReconnectRelease(&lease) || !matches) return false;
    }
    return true;
}

bool xmqttBenchReconnectRetire(void)
{
    if (!xmqttReconnectClose(controller) || xmqttReconnectWaitFor(controller, 10000) != XWAIT_OK ||
        !xmqttReconnectDestroy(controller)) return false;
    controller = NULL;
    return true;
}

bool xmqttBenchReconnectStop(void)
{
    return xrtTaskPoolDestroy(pool) && xrtNetEngineDestroy(engine);
}
