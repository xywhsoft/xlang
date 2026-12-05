#include "subscription_batch_fault_peer.h"
#include "../native/xmqtt_reconnect_internal.h"

static xmqttclientstatus refuse(xnetengine* engine, uint64 affinity, const xmqttclientconfig* config,
    xmqttsession* session, const xmqttpacket* packet, void* data, xmqttclient** client)
{
    (void)engine; (void)affinity; (void)config; (void)session; (void)packet; (void)data; (void)client;
    return XMQTT_STATUS_TRANSPORT;
}

bool xmqttTestSubscriptionBatchAllocation(void)
{
    XL6XmqttPacket* packet = NULL;
    xnetengine* engine = NULL;
    xtaskpool* cleanup = NULL;
    xmqttreconnect* controller = NULL;
    xallocationbudget* budget = NULL;
    xallocationscope scope = {0};
    xvalue* filter = xrtValueBytes(XRT_BYTES_LITERAL("fault/+"));
    bool ok = false;
    if (!filter || xl6XmqttPacketOpen(0, 1, &packet) || !xl6XmqttPacketStart(packet, XMQTT_PACKET_SUBSCRIBE) ||
        !xl6XmqttPacketAddTopic(packet, filter, 1)) goto done;

    xnetengineconfig net;
    xrtNetEngineConfigInit(&net);
    net.Workers = 1;
    engine = xrtNetEngineCreate(&net);
    if (!engine || !xrtNetEngineStart(engine)) goto done;
    const xtaskpoolconfig pool = {1, 8, 0};
    cleanup = xrtTaskPoolCreate(&pool);
    if (!cleanup) goto done;

    xmqttreconnectconfig reconnect;
    if (!xmqttReconnectConfigInit(&reconnect)) goto done;
    reconnect.Factory = refuse;
    const xmqttpacket connect = {.Type = XMQTT_PACKET_CONNECT,
        .Body.Connect = {.CleanStart = true, .ClientId = XRT_STR_LITERAL("subscription-batch-fault")}};
    XL6XmqttSubscriptionsConfig config;
    if (!xl6XmqttSubscriptionsDefaults(&config)) goto done;
    config.MaxFilters = 4;
    config.MaxBatch = 4;
    const XL6XmqttInitialSubscription groups[] = {{packet, NULL}, {packet, NULL}, {packet, NULL},
        {packet, NULL}, {packet, NULL}};
    const XL6XmqttSubscriptionStart input = {.config = &config, .initial = groups, .count = 5};

    if (!xrtAllocationBudgetCreate(1, &budget) || !xrtAllocationBudgetEnter(budget, &scope)) goto done;
    bool failed = !xl6XmqttCreateSubscribed(engine, cleanup, 0, &reconnect, &connect, &input, NULL, NULL, &controller);
    const xerror* error = xrtGetError();
    bool memory = error && xrtErrorKind(error) == XERR_MEMORY;
    if (!xrtAllocationBudgetLeave(&scope)) goto done;
    xrtClearError();
    xallocationbudgetinfo funded = {.Size = sizeof(funded)};
    if (!failed || !memory || controller || !xrtAllocationBudgetInfo(budget, &funded) ||
        !funded.Rejections || funded.LiveCount || funded.LiveBytes) goto done;

    config.MaxBatch = 5;
    if (xl6XmqttCreateSubscribed(engine, cleanup, 0, &reconnect, &connect, &input, NULL, NULL, &controller) ||
        controller || reconnect.Subscriptions) goto done;
    xrtClearError();
    config.MaxBatch = 4;
    if (!xl6XmqttCreateSubscribed(engine, cleanup, 0, &reconnect, &connect, &input, NULL, NULL, &controller)) goto done;
    xmqttsubscriptionsinfo info;
    ok = xmqttReconnectSubscriptionsInfo(controller, &info) && info.Revision == 5 && info.Admitted == 5 && info.Filters == 1;

done:
    if (scope.Budget && !xrtAllocationBudgetLeave(&scope)) ok = false;
    xrtAllocationBudgetFree(budget);
    if (controller && !xmqttReconnectDestroy(controller)) ok = false;
    if (cleanup && !xrtTaskPoolDestroy(cleanup)) ok = false;
    if (engine && !xrtNetEngineDestroy(engine)) ok = false;
    if (packet && !xl6XmqttPacketPolicy.Destroy(packet)) ok = false;
    xrtValueRelease(filter);
    return ok;
}
