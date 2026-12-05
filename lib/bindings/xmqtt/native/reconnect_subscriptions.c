#include "xmqtt_reconnect_internal.h"

int xl6XmqttSubscriptionsDefaults(XL6XmqttSubscriptionsConfig* output)
{
    xmqttsubscriptionsconfig native;
    if (!xmqttSubscriptionsConfigInit(&native)) return 0;
    *output = (XL6XmqttSubscriptionsConfig){native.Size, native.MaxFilters, native.MaxBytes, native.MaxBatch,
        native.OperationTimeout, native.RetryDelay, native.FailOnRejected};
    return 1;
}

static bool borrowInitial(const XL6XmqttInitialSubscription* group, const void* batch,
    const xmqttpacket* connect, XL6XmqttProperties* properties, XL6XmqttProperties* will, xmqttpacket* output)
{
    const xmqttpacket* packet = xl6XmqttPacketBorrowBatch(group->Packet, batch);
    if (!packet) return false;
    *output = *packet;
    if (!group->Properties) return true;
    if (group->Properties == properties) output->Properties = connect->Properties;
    else if (group->Properties == will) output->Properties = connect->Body.Connect.WillProperties;
    else return xl6XmqttPropertiesBorrowBatch(group->Properties, batch, &output->Properties);
    return true;
}

bool xl6XmqttCreateSubscribed(xnetengine* engine, xtaskpool* pool, uint64 affinity, xmqttreconnectconfig* reconnect,
    const xmqttpacket* connect, const XL6XmqttSubscriptionStart* start, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, xmqttreconnect** controller)
{
    const XL6XmqttSubscriptionsConfig* config = start->config;
    const xmqttsubscriptionsconfig native = {config->Size, config->MaxFilters, config->MaxBytes, config->MaxBatch,
        config->OperationTimeout, config->RetryDelay, config->FailOnRejected, start->notify, start->data};
    xmqttpacket local[4];
    xmqttpacket* initial = NULL;
    if (start->count) {
        initial = start->count <= sizeof(local) / sizeof(*local) ? local : xrtCalloc(start->count, sizeof(*initial));
        if (!initial) return false;
    }
    size_t borrowed = 0;
    const xmqttreconnectsubscriptionplan plan = {&native, initial, start->count};
    bool built = true;
    while (built && borrowed < start->count) {
        size_t i = borrowed++;
        built = borrowInitial(&start->initial[i], &plan, connect, properties, will, &initial[i]);
    }
    reconnect->Subscriptions = &plan;
    bool created = built && xmqttReconnectCreate(engine, pool, affinity, reconnect, connect, controller);
    reconnect->Subscriptions = NULL;
    while (borrowed) {
        const XL6XmqttInitialSubscription* group = &start->initial[--borrowed];
        if (group->Properties) xl6XmqttPropertiesEndBatch(group->Properties, &plan);
        xl6XmqttPacketEndBatch(group->Packet, &plan);
    }
    if (initial && initial != local) xrtFree(initial);
    return created;
}

int xl6XmqttReconnectEventSubscriptionsInfo(xmqttreconnect* controller, xmqttsubscriptionsinfo* output)
{
    return xmqttReconnectSubscriptionsInfo(controller, output);
}

int xl6XmqttReconnectEventSubscriptionInfo(xmqttreconnect* controller, xstrview filter, xmqttsubscriptionintentinfo* output)
{
    xerror* previous = xrtTakeError();
    int found = xmqttReconnectSubscriptionInfo(controller, filter, output) ? 1 : xrtGetError() ? -1 : 0;
    if (found < 0) xrtErrorFree(previous);
    else if (previous) xrtSetErrorTake(previous);
    return found;
}

typedef xmqttclientadmission (*SubmitIntent)(xmqttreconnect*, const xmqttpacket*, uint64*);

static xmqttclientadmission submitIntent(xmqttreconnect* controller, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, uint64* revision, SubmitIntent submit)
{
    XL6XmqttPacketLoan loan;
    if (!xl6XmqttPacketBorrowDescriptor(packet, &loan)) return XMQTT_ADMISSION_ERROR;
    XL6XmqttPropertyLoans propertyLoans = {0};
    xmqttpacket prepared;
    const xmqttpacket* request = xl6XmqttWithProperties(loan.descriptor, properties, NULL, &propertyLoans, &prepared);
    xmqttclientadmission status = request ? submit(controller, request, revision) : XMQTT_ADMISSION_ERROR;
    xl6XmqttEndPropertyLoans(&propertyLoans);
    xl6XmqttPacketEndDescriptor(packet);
    return status;
}

int xl6XmqttReconnectEventSubscribeIntent(xmqttreconnect* controller, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, uint64* revision)
{
    return submitIntent(controller, packet, properties, revision, xmqttReconnectSubscribeIntent);
}

int xl6XmqttReconnectEventUnsubscribeIntent(xmqttreconnect* controller, XL6XmqttPacket* packet,
    XL6XmqttProperties* properties, uint64* revision)
{
    return submitIntent(controller, packet, properties, revision, xmqttReconnectUnsubscribeIntent);
}

xmqttpackettype xl6XmqttSubscriptionRequestType(const xmqttpacket* request) { return request->Type; }
uint16 xl6XmqttSubscriptionRequestIdentifier(const xmqttpacket* request) { return request->Identifier; }
size_t xl6XmqttSubscriptionRequestCount(const xmqttpacket* request) { return request->Body.Topics.Count; }
size_t xl6XmqttSubscriptionRequestPropertyCount(const xmqttpacket* request) { return request->Properties.Count; }

static const xmqttsubscription* topicAt(const xmqttpacket* request, size_t index)
{
    if (index < request->Body.Topics.Count) return &request->Body.Topics.Data[index];
    xrtSetErrorKind(XERR_RANGE);
    return NULL;
}

xbytesview xl6XmqttSubscriptionRequestFilter(const xmqttpacket* request, size_t index)
{
    const xmqttsubscription* topic = topicAt(request, index);
    return topic ? (xbytesview){(const unsigned char*)topic->Filter.Data, topic->Filter.Size} : (xbytesview){0};
}

int xl6XmqttSubscriptionRequestOptions(const xmqttpacket* request, size_t index, uint8* output)
{
    const xmqttsubscription* topic = topicAt(request, index);
    if (!topic) return 0;
    *output = topic->Options;
    return 1;
}

static const xmqttproperty* propertyAt(const xmqttpacket* request, size_t index)
{
    if (index < request->Properties.Count) return &request->Properties.Data[index];
    xrtSetErrorKind(XERR_RANGE);
    return NULL;
}

int xl6XmqttSubscriptionRequestProperty(const xmqttpacket* request, size_t index, XL6XmqttProperty* output)
{
    const xmqttproperty* property = propertyAt(request, index);
    if (!property) return 0;
    xl6XmqttProjectProperty(property, (xbytesview){0}, output);
    return 1;
}

xbytesview xl6XmqttSubscriptionRequestPropertyFirst(const xmqttpacket* request, size_t index)
{
    const xmqttproperty* property = propertyAt(request, index);
    return property ? xl6XmqttPropertyField(property, false) : (xbytesview){0};
}

xbytesview xl6XmqttSubscriptionRequestPropertySecond(const xmqttpacket* request, size_t index)
{
    const xmqttproperty* property = propertyAt(request, index);
    return property ? xl6XmqttPropertyField(property, true) : (xbytesview){0};
}
