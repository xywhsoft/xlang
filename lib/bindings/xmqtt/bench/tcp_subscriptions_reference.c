#include "tcp_subscriptions_reference.h"

static xnetengine* engine;
static xtaskpool* pool;
static xmqttreconnect* controller;
static xmqttreconnectconfig options;
static xmqttsubscriptionsconfig subscriptions;

static const xmqttsubscription topic = {XRT_STR_LITERAL("tea/+"), 1};
static const xmqttpacket intent = {.Type = XMQTT_PACKET_SUBSCRIBE, .Flags = 2, .Body.Topics = {&topic, 1}};

static xmqttclientstatus refuse(xnetengine* scope, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttpacket* packet, void* data, xmqttclient** output)
{
    (void)scope; (void)affinity; (void)config; (void)session; (void)packet; (void)data; (void)output;
    return XMQTT_STATUS_TRANSPORT;
}

bool xmqttBenchSubscriptionsPrepare(void)
{
    if (!xmqttReconnectConfigInit(&options) || !xmqttSubscriptionsConfigInit(&subscriptions)) return false;
    options.InitialDelay = 30000;
    options.MaxDelay = 30000;
    options.JitterPermille = 0;
    options.Factory = refuse;
    subscriptions.MaxFilters = 4;
    subscriptions.MaxBatch = 4;
    xnetengineconfig net;
    xrtNetEngineConfigInit(&net);
    net.Workers = 1;
    engine = xrtNetEngineCreate(&net);
    if (!engine || !xrtNetEngineStart(engine)) return false;
    const xtaskpoolconfig cleanup = {1, 8, 0};
    pool = xrtTaskPoolCreate(&cleanup);
    return pool != NULL;
}

bool xmqttBenchSubscriptionsStart(void)
{
    const xmqttpacket packet = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("subscription-bench")}};
    const xmqttreconnectsubscriptionplan plan = {&subscriptions, &intent, 1};
    options.Subscriptions = &plan;
    bool created = xmqttReconnectCreate(engine, pool, 0, &options, &packet, &controller);
    options.Subscriptions = NULL;
    return created;
}

bool xmqttBenchSubscriptionsWaiting(void)
{
    double deadline = xrtTimer() + 10.0;
    while (xrtTimer() < deadline) {
        xmqttreconnectinfo info;
        if (!xmqttReconnectInfo(controller, &info)) return false;
        if (info.State == XMQTT_RECONNECT_WAITING && info.Attempts == 1) return true;
        xrtSleep(1);
    }
    return false;
}

bool xmqttBenchSubscriptionsLookup(int count)
{
    for (int index = 0; index < count; ++index) {
        xmqttsubscriptionintentinfo info;
        if (!xmqttReconnectSubscriptionInfo(controller, topic.Filter, &info) ||
            info.Revision != 1 || !info.Pending || info.Options != 1) return false;
    }
    return true;
}

bool xmqttBenchSubscriptionsSubmit(int count)
{
    for (int index = 0; index < count; ++index) {
        uint64 revision = 0;
        if (xmqttReconnectSubscribeIntent(controller, &intent, &revision) != XMQTT_ADMISSION_ACCEPTED ||
            revision != (uint64)index + 2) return false;
    }
    return true;
}

bool xmqttBenchSubscriptionsRetire(void)
{
    if (!xmqttReconnectClose(controller) || xmqttReconnectWaitFor(controller, 10000) != XWAIT_OK ||
        !xmqttReconnectDestroy(controller)) return false;
    controller = NULL;
    return true;
}

bool xmqttBenchSubscriptionsStop(void)
{
    return xrtTaskPoolDestroy(pool) && xrtNetEngineDestroy(engine);
}
