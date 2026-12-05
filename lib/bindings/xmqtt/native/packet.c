#include "xlang_xmqtt_packet.h"

enum { PACKET_BODY_OWNERS = 5 };

struct XL6XmqttPacket {
    xmqttpacket packet;
    xmqttcodecbuffers bank[2];
    xvalue* input;
    xvalue* bodyOwners[PACKET_BODY_OWNERS];
    xvalue** topicOwners;
    size_t borrowedTopics;
    xerror* readError;
    bool readFailed;
    const void* active;
    bool bankIndex;
    bool bodyReplaced;
};

_Static_assert(_Alignof(XL6XmqttPacket) >= _Alignof(xmqttproperty), "packet property alignment");
_Static_assert(_Alignof(xmqttproperty) >= _Alignof(xmqttsubscription), "packet topic alignment");
_Static_assert(_Alignof(xmqttsubscription) >= _Alignof(xvalue*), "packet topic owner alignment");

static bool fail(xerrkind kind, int32 error, cstr message)
{
    xrtSetErrorInfo(kind, "xrt.mqtt", error, message);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttPacket* value = raw;
    return !value->active || fail(XERR_STATE, XMQTT_CODEC_ARGUMENT, "MQTT packet operation is active");
}

static bool begin(XL6XmqttPacket* value)
{
    if (!allowClose(value)) return false;
    value->active = value;
    return true;
}

static bool hasTopics(xmqttpackettype type)
{
    return type == XMQTT_PACKET_SUBSCRIBE || type == XMQTT_PACKET_UNSUBSCRIBE;
}

static bool hasReasons(xmqttpackettype type)
{
    return type == XMQTT_PACKET_SUBACK || type == XMQTT_PACKET_UNSUBACK;
}

static bool requireType(bool correct)
{
    return correct || fail(XERR_STATE, XMQTT_CODEC_ARGUMENT, "MQTT packet body has a different type");
}

static void releaseOwners(xvalue** owners, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        xrtValueRelease(owners[i]);
        owners[i] = NULL;
    }
}

static void clearPacket(XL6XmqttPacket* value)
{
    if (hasTopics(value->packet.Type)) {
        size_t count = value->packet.Body.Topics.Count;
        if (count > value->borrowedTopics)
            releaseOwners(value->topicOwners + value->borrowedTopics, count - value->borrowedTopics);
    }
    releaseOwners(value->bodyOwners, PACKET_BODY_OWNERS);
    xrtValueRelease(value->input);
    value->input = NULL;
    value->borrowedTopics = 0;
    value->bodyReplaced = false;
}

static bool traceValue(const xvalue* owner, XL6_ModuleOwnershipVisit visit, void* user)
{
    return !owner || visit(xrtValueOwnership(owner), user);
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XmqttPacket* value = raw;
    if (!traceValue(value->input, visit, user)) return false;
    for (size_t i = 0; i < PACKET_BODY_OWNERS; ++i)
        if (!traceValue(value->bodyOwners[i], visit, user)) return false;
    if (hasTopics(value->packet.Type)) {
        for (size_t i = value->borrowedTopics; i < value->packet.Body.Topics.Count; ++i)
            if (!traceValue(value->topicOwners[i], visit, user)) return false;
    }
    return true;
}

void xl6XmqttPacketRollback(XL6XmqttPacket* value)
{
    xrtFree(value);
}

static bool destroy(void* raw)
{
    XL6XmqttPacket* value = raw;
    if (!begin(value)) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        value->active = NULL;
        return false;
    }
    clearPacket(value);
    (void)xrtOwnershipScopeEnd(&mutation);
    xrtErrorFree(value->readError);
    xl6XmqttPacketRollback(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttPacketPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.packet", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .TraceRaw = trace, .RequestClose = allowClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttPacketOpen(size_t propertyCapacity, size_t topicCapacity, XL6XmqttPacket** output)
{
    *output = NULL;
    const size_t propertyStride = 2 * sizeof(xmqttproperty);
    const size_t topicStride = 2 * sizeof(xmqttsubscription) + sizeof(xvalue*);
    if (propertyCapacity > (SIZE_MAX - sizeof(XL6XmqttPacket)) / propertyStride ||
        topicCapacity > (SIZE_MAX - sizeof(XL6XmqttPacket) - propertyCapacity * propertyStride) / topicStride) {
        fail(XERR_RANGE, XMQTT_CODEC_CAPACITY, "MQTT packet storage size overflows");
        return -1;
    }
    XL6XmqttPacket* value = xrtMalloc(sizeof(*value) + propertyCapacity * propertyStride + topicCapacity * topicStride);
    if (!value) return -1;
    *value = (XL6XmqttPacket){0};
    unsigned char* storage = (unsigned char*)value + sizeof(*value);
    size_t propertyBytes = propertyCapacity * sizeof(xmqttproperty);
    size_t topicBytes = topicCapacity * sizeof(xmqttsubscription);
    for (size_t i = 0; i < 2; ++i) {
        value->bank[i] = (xmqttcodecbuffers){
            propertyCapacity ? (xmqttproperty*)(storage + i * propertyBytes) : NULL, propertyCapacity,
            topicCapacity ? (xmqttsubscription*)(storage + 2 * propertyBytes + i * topicBytes) : NULL, topicCapacity
        };
    }
    value->topicOwners = topicCapacity ? (xvalue**)(storage + 2 * (propertyBytes + topicBytes)) : NULL;
    *output = value;
    return 0;
}

static bool getBytes(const xvalue* input, xbytesview* bytesView)
{
    return xrtValueGetBytes(input, bytesView) || fail(XERR_TYPE, XMQTT_CODEC_ARGUMENT, "expected MQTT byte value");
}

static bool replacePacket(XL6XmqttPacket* value, const xmqttpacket* packet, xvalue* input)
{
    xvalue* held = input ? xrtValueRetain(input) : NULL;
    if (input && !held) return false;
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        xrtValueRelease(held);
        return false;
    }
    clearPacket(value);
    value->packet = *packet;
    if (held) value->bankIndex = !value->bankIndex;
    value->input = held;
    value->borrowedTopics = hasTopics(packet->Type) ? packet->Body.Topics.Count : 0;
    (void)xrtOwnershipScopeEnd(&mutation);
    return true;
}

static void saveReadError(XL6XmqttPacket* value, bool failed, xerror* error)
{
    xrtErrorFree(value->readError);
    value->readError = error;
    value->readFailed = failed;
}

bool xl6XmqttPacketStart(XL6XmqttPacket* value, xmqttpackettype type)
{
    if (!begin(value)) return false;
    xmqttpacket packet;
    bool ok = xmqttPacketInit(type, &packet) && replacePacket(value, &packet, NULL);
    if (ok) saveReadError(value, false, NULL);
    value->active = NULL;
    return ok;
}

typedef xmqttcodecstatus (*PacketRead)(xbytesview, xmqttdirection, const xmqttcodecconfig*,
    const xmqttcodecbuffers*, xmqttpacket*, xmqttcodecissue*);

static inline void readPacket(XL6XmqttPacket* value, xvalue* input, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttCodecReport* report, PacketRead decode)
{
    if (!begin(value)) return;
    xerror* earlier = xrtTakeError();
    xbytesview wire;
    xmqttpacket packet;
    xmqttcodecissue issue = {.Status = XMQTT_CODEC_MORE};
    xmqttcodecstatus status = XMQTT_CODEC_LOCAL_ERROR;
    if (getBytes(input, &wire)) {
        status = decode(wire, direction, config, &value->bank[!value->bankIndex], &packet, &issue);
        if (status == XMQTT_CODEC_DONE && !replacePacket(value, &packet, input)) {
            status = XMQTT_CODEC_LOCAL_ERROR;
            issue = (xmqttcodecissue){.Status = XMQTT_CODEC_MORE};
        }
    }
    saveReadError(value, status < XMQTT_CODEC_MORE, xrtTakeError());
    *report = (XL6XmqttCodecReport){.Status = status, .HasIssue = issue.Status != XMQTT_CODEC_MORE, .Issue = issue};
    if (status == XMQTT_CODEC_DONE) report->Consumed = packet.Wire.Size;
    if (value->readError) {
        report->ErrorKind = xrtErrorKind(value->readError);
        report->ErrorCode = xrtErrorCode(value->readError);
    }
    value->active = NULL;
    xrtSetErrorTake(earlier);
}

void xl6XmqttPacketRead5(XL6XmqttPacket* value, xvalue* input, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttCodecReport* report)
{
    readPacket(value, input, direction, config, report, xmqttPacketRead5);
}

void xl6XmqttPacketRead311(XL6XmqttPacket* value, xvalue* input, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttCodecReport* report)
{
    readPacket(value, input, direction, config, report, xmqttPacketRead311);
}

bool xl6XmqttPacketRaiseReadError(XL6XmqttPacket* value)
{
    if (!allowClose(value)) return false;
    bool failed = value->readFailed;
    xerror* error = value->readError;
    value->readError = NULL;
    value->readFailed = false;
    if (error) xrtSetErrorTake(error);
    return !failed;
}

static xbytesview textBytes(xstrview text)
{
    return (xbytesview){(cbytes)text.Data, text.Size};
}

static xstrview byteText(xbytesview bytesView)
{
    return (xstrview){(cstr)bytesView.Data, bytesView.Size};
}

static xbytesview present(xbytesview field)
{
    static const unsigned char empty = 0;
    if (!field.Data) field.Data = &empty;
    return field;
}

static XL6XmqttByteRange range(xbytesview input, xbytesview field)
{
    if (input.Data && field.Data) return xl6XmqttRange(input, field.Data, field.Size);
    return (XL6XmqttByteRange){0, field.Size};
}

static xbytesview bodySource(const XL6XmqttPacket* value)
{
    return value->bodyReplaced ? (xbytesview){0} : value->packet.Wire;
}

int xl6XmqttPacketInfo(const XL6XmqttPacket* value, XL6XmqttPacketInfo* output)
{
    const xmqttpacket* packet = &value->packet;
    if (!requireType(packet->Type != 0)) return 0;
    *output = (XL6XmqttPacketInfo){packet->Type, packet->Flags, packet->Identifier,
        packet->Reason, packet->SessionPresent, packet->Properties.Count, {0, packet->Wire.Size}};
    return 1;
}

int xl6XmqttPacketConnect(const XL6XmqttPacket* value, XL6XmqttConnect* output)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT)) return 0;
    const xmqttconnectpacket* body = &value->packet.Body.Connect;
    xbytesview source = bodySource(value);
    *output = (XL6XmqttConnect){
        {body->CleanStart, body->KeepAlive, body->HasWill, body->WillRetain, body->WillQos,
         body->HasUsername, body->HasPassword},
        body->WillProperties.Count, range(source, textBytes(body->ClientId)),
        range(source, textBytes(body->WillTopic)), range(source, body->WillPayload),
        range(source, textBytes(body->Username)), range(source, body->Password)
    };
    return 1;
}

int xl6XmqttPacketPublish(const XL6XmqttPacket* value, XL6XmqttPublish* output)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_PUBLISH)) return 0;
    const xmqttpublishpacket* body = &value->packet.Body.Publish;
    xbytesview source = bodySource(value);
    *output = (XL6XmqttPublish){range(source, textBytes(body->Topic)), range(source, body->Payload)};
    return 1;
}

size_t xl6XmqttPacketTopicCount(const XL6XmqttPacket* value)
{
    return hasTopics(value->packet.Type) ? value->packet.Body.Topics.Count : 0;
}

static const xmqttsubscription* getTopic(const XL6XmqttPacket* value, size_t index)
{
    if (index < xl6XmqttPacketTopicCount(value)) return value->packet.Body.Topics.Data + index;
    fail(XERR_RANGE, XMQTT_CODEC_ARGUMENT, "MQTT topic index is out of range");
    return NULL;
}

int xl6XmqttPacketTopic(const XL6XmqttPacket* value, size_t index, XL6XmqttSubscription* output)
{
    const xmqttsubscription* topic = getTopic(value, index);
    if (!topic) return 0;
    xbytesview source = index < value->borrowedTopics ? value->packet.Wire : (xbytesview){0};
    *output = (XL6XmqttSubscription){topic->Options, range(source, textBytes(topic->Filter))};
    return 1;
}

xbytesview xl6XmqttPacketCopyFilter(const XL6XmqttPacket* value, size_t index)
{
    const xmqttsubscription* topic = getTopic(value, index);
    return topic ? present(textBytes(topic->Filter)) : (xbytesview){0};
}

static const xmqttproperty* getProperty(const XL6XmqttPacket* value, size_t index, bool will)
{
    if (will && !requireType(value->packet.Type == XMQTT_PACKET_CONNECT)) return NULL;
    xmqttpropertylist list = will ? value->packet.Body.Connect.WillProperties : value->packet.Properties;
    if (index < list.Count) return list.Data + index;
    fail(XERR_RANGE, XMQTT_CODEC_ARGUMENT, "MQTT property index is out of range");
    return NULL;
}

int xl6XmqttPacketProperty(const XL6XmqttPacket* value, size_t index, bool will, XL6XmqttProperty* output)
{
    const xmqttproperty* row = getProperty(value, index, will);
    if (!row) return 0;
    xl6XmqttProjectProperty(row, value->packet.Wire, output);
    return 1;
}

xbytesview xl6XmqttPacketCopyPropertyFirst(const XL6XmqttPacket* value, size_t index, bool will)
{
    const xmqttproperty* row = getProperty(value, index, will);
    return row ? xl6XmqttPropertyField(row, false) : (xbytesview){0};
}

xbytesview xl6XmqttPacketCopyPropertySecond(const XL6XmqttPacket* value, size_t index, bool will)
{
    const xmqttproperty* row = getProperty(value, index, will);
    return row ? xl6XmqttPropertyField(row, true) : (xbytesview){0};
}

xbytesview xl6XmqttPacketCopyWire(const XL6XmqttPacket* value)
{
    return value->packet.Wire;
}

xbytesview xl6XmqttPacketCopyClientId(const XL6XmqttPacket* value)
{
    return requireType(value->packet.Type == XMQTT_PACKET_CONNECT) ?
        present(textBytes(value->packet.Body.Connect.ClientId)) : (xbytesview){0};
}

xbytesview xl6XmqttPacketCopyWillTopic(const XL6XmqttPacket* value)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT) || !value->packet.Body.Connect.HasWill)
        return (xbytesview){0};
    return present(textBytes(value->packet.Body.Connect.WillTopic));
}

xbytesview xl6XmqttPacketCopyWillPayload(const XL6XmqttPacket* value)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT) || !value->packet.Body.Connect.HasWill)
        return (xbytesview){0};
    return present(value->packet.Body.Connect.WillPayload);
}

xbytesview xl6XmqttPacketCopyUsername(const XL6XmqttPacket* value)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT) || !value->packet.Body.Connect.HasUsername)
        return (xbytesview){0};
    return present(textBytes(value->packet.Body.Connect.Username));
}

xbytesview xl6XmqttPacketCopyPassword(const XL6XmqttPacket* value)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT) || !value->packet.Body.Connect.HasPassword)
        return (xbytesview){0};
    return present(value->packet.Body.Connect.Password);
}

xbytesview xl6XmqttPacketCopyTopic(const XL6XmqttPacket* value)
{
    return requireType(value->packet.Type == XMQTT_PACKET_PUBLISH) ?
        present(textBytes(value->packet.Body.Publish.Topic)) : (xbytesview){0};
}

xbytesview xl6XmqttPacketCopyPayload(const XL6XmqttPacket* value)
{
    return requireType(value->packet.Type == XMQTT_PACKET_PUBLISH) ?
        present(value->packet.Body.Publish.Payload) : (xbytesview){0};
}

int xl6XmqttPacketReasons(const XL6XmqttPacket* value, XL6XmqttByteRange* output)
{
    if (!requireType(hasReasons(value->packet.Type))) return 0;
    *output = range(bodySource(value), value->packet.Body.Reasons);
    return 1;
}

xbytesview xl6XmqttPacketCopyReasons(const XL6XmqttPacket* value)
{
    return requireType(hasReasons(value->packet.Type)) ? present(value->packet.Body.Reasons) : (xbytesview){0};
}

bool xl6XmqttPacketSetHeader(XL6XmqttPacket* value, uint8 flags, uint16 identifier, uint8 reason, bool sessionPresent)
{
    if (!allowClose(value) || !requireType(value->packet.Type != 0)) return false;
    value->packet.Flags = flags;
    value->packet.Identifier = identifier;
    value->packet.Reason = reason;
    value->packet.SessionPresent = sessionPresent;
    return true;
}

static bool setBody(XL6XmqttPacket* value, const xmqttpacketbody* body, xvalue* const* owners, size_t count)
{
    if (!begin(value)) return false;
    xvalue* held[PACKET_BODY_OWNERS] = {0};
    bool ok = false;
    size_t i = 0;
    for (; i < count; ++i) {
        if (owners[i] && !(held[i] = xrtValueRetain(owners[i]))) break;
    }
    xrtownershipscope mutation = {0};
    if (i == count && xrtOwnershipMutationBegin(&mutation)) {
        releaseOwners(value->bodyOwners, PACKET_BODY_OWNERS);
        for (size_t j = 0; j < count; ++j) value->bodyOwners[j] = held[j];
        value->packet.Body = *body;
        value->bodyReplaced = true;
        ok = xrtOwnershipScopeEnd(&mutation);
    } else {
        releaseOwners(held, i);
    }
    value->active = NULL;
    return ok;
}

static bool bodyBytes(xvalue** owner, xbytesview* view)
{
    if (!getBytes(*owner, view)) return false;
    if (!view->Size) {
        *view = (xbytesview){0};
        *owner = NULL;
    }
    return true;
}

bool xl6XmqttPacketSetConnect(XL6XmqttPacket* value, const XL6XmqttConnectOptions* options,
    xvalue* clientId, xvalue* willTopic, xvalue* willPayload, xvalue* username, xvalue* password)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_CONNECT)) return false;
    xvalue* owners[] = {clientId, willTopic, willPayload, username, password};
    xbytesview fields[5];
    for (size_t i = 0; i < 5; ++i)
        if (!bodyBytes(&owners[i], &fields[i])) return false;
    xmqttpacketbody body = {.Connect = {
        .CleanStart = options->CleanStart, .KeepAlive = options->KeepAlive, .ClientId = byteText(fields[0]),
        .HasWill = options->HasWill, .WillRetain = options->WillRetain, .WillQos = options->WillQos,
        .WillProperties = value->packet.Body.Connect.WillProperties,
        .WillTopic = byteText(fields[1]), .WillPayload = fields[2],
        .HasUsername = options->HasUsername, .HasPassword = options->HasPassword,
        .Username = byteText(fields[3]), .Password = fields[4]
    }};
    return setBody(value, &body, owners, 5);
}

bool xl6XmqttPacketSetPublish(XL6XmqttPacket* value, xvalue* topic, xvalue* payload)
{
    if (!requireType(value->packet.Type == XMQTT_PACKET_PUBLISH)) return false;
    xbytesview topicView, payloadView;
    if (!bodyBytes(&topic, &topicView) || !bodyBytes(&payload, &payloadView)) return false;
    xmqttpacketbody body = {.Publish = {byteText(topicView), payloadView}};
    xvalue* owners[] = {topic, payload};
    return setBody(value, &body, owners, 2);
}

bool xl6XmqttPacketSetReasons(XL6XmqttPacket* value, xvalue* reasons)
{
    if (!requireType(hasReasons(value->packet.Type))) return false;
    xmqttpacketbody body = {0};
    if (!bodyBytes(&reasons, &body.Reasons)) return false;
    return setBody(value, &body, &reasons, 1);
}

bool xl6XmqttPacketAddTopic(XL6XmqttPacket* value, xvalue* filter, uint8 options)
{
    if (!requireType(hasTopics(value->packet.Type)) || !begin(value)) return false;
    xmqttsubscriptionlist* list = &value->packet.Body.Topics;
    xmqttcodecbuffers* bank = &value->bank[value->bankIndex];
    size_t index = list->Count;
    bool ok = false;
    xbytesview field;
    if (index >= bank->TopicCapacity) {
        fail(XERR_RANGE, XMQTT_CODEC_CAPACITY, "MQTT topic storage is full");
    } else if (index && list->Data != bank->Topics) {
        fail(XERR_STATE, XMQTT_CODEC_ARGUMENT, "invalid decoded MQTT topic storage");
    } else if (getBytes(filter, &field)) {
        xvalue* held = xrtValueRetain(filter);
        xrtownershipscope mutation = {0};
        if (held && xrtOwnershipMutationBegin(&mutation)) {
            bank->Topics[index] = (xmqttsubscription){byteText(field), options};
            value->topicOwners[index] = held;
            *list = (xmqttsubscriptionlist){bank->Topics, index + 1};
            ok = xrtOwnershipScopeEnd(&mutation);
        } else {
            xrtValueRelease(held);
        }
    }
    value->active = NULL;
    return ok;
}

typedef struct PacketPropertiesBorrow {
    XL6XmqttProperties* properties;
    XL6XmqttProperties* will;
} PacketPropertiesBorrow;

static const xmqttpacket* borrowProperties(const xmqttpacket* packet, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, PacketPropertiesBorrow* borrow, xmqttpacket* prepared)
{
    if (!properties && !will) return packet;
    if (will && !requireType(packet->Type == XMQTT_PACKET_CONNECT)) return NULL;
    *prepared = *packet;
    if (properties) {
        if (!xl6XmqttPropertiesBorrow(properties, &prepared->Properties)) return NULL;
        borrow->properties = properties;
    }
    if (will && will == properties) {
        prepared->Body.Connect.WillProperties = prepared->Properties;
    } else if (will) {
        if (!xl6XmqttPropertiesBorrow(will, &prepared->Body.Connect.WillProperties)) return NULL;
        borrow->will = will;
    }
    return prepared;
}

static void returnProperties(PacketPropertiesBorrow* borrow)
{
    if (borrow->will) xl6XmqttPropertiesEndBorrow(borrow->will);
    if (borrow->properties) xl6XmqttPropertiesEndBorrow(borrow->properties);
}

int xl6XmqttPacketSize5(XL6XmqttPacket* value, xmqttdirection direction, const xmqttcodecconfig* config,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, size_t* required)
{
    if (!begin(value)) return 0;
    xmqttpacket prepared;
    PacketPropertiesBorrow borrow = {0};
    const xmqttpacket* packet = borrowProperties(&value->packet, properties, will, &borrow, &prepared);
    bool ok = packet && xmqttPacketSize5(packet, direction, config, required);
    returnProperties(&borrow);
    value->active = NULL;
    return ok;
}

int xl6XmqttPacketSize311(XL6XmqttPacket* value, xmqttdirection direction, const xmqttcodecconfig* config, size_t* required)
{
    if (!begin(value)) return 0;
    bool ok = xmqttPacketSize311(&value->packet, direction, config, required);
    value->active = NULL;
    return ok;
}

int xl6XmqttPacketWrite5(XL6XmqttPacket* value, void* output, size_t capacity, xmqttdirection direction,
    const xmqttcodecconfig* config, XL6XmqttProperties* properties, XL6XmqttProperties* will, size_t* written)
{
    if (!begin(value)) return 0;
    xmqttpacket prepared;
    PacketPropertiesBorrow borrow = {0};
    const xmqttpacket* packet = borrowProperties(&value->packet, properties, will, &borrow, &prepared);
    bool ok = packet && xmqttPacketWrite5(output, capacity, packet, direction, config, written);
    returnProperties(&borrow);
    value->active = NULL;
    return ok;
}

int xl6XmqttPacketWrite311(XL6XmqttPacket* value, void* output, size_t capacity, xmqttdirection direction,
    const xmqttcodecconfig* config, size_t* written)
{
    if (!begin(value)) return 0;
    bool ok = xmqttPacketWrite311(output, capacity, &value->packet, direction, config, written);
    value->active = NULL;
    return ok;
}

bool xl6XmqttPacketBorrowDescriptor(XL6XmqttPacket* value, XL6XmqttPacketLoan* loan)
{
    if (!begin(value)) return false;
    *loan = (XL6XmqttPacketLoan){&value->packet, value->input,
        value->bodyReplaced ? value->bodyOwners[0] : value->input};
    return true;
}

void xl6XmqttPacketEndDescriptor(XL6XmqttPacket* value)
{
    value->active = NULL;
}

const xmqttpacket* xl6XmqttPacketBorrowBatch(XL6XmqttPacket* value, const void* batch)
{
    if (value->active != batch && !begin(value)) return NULL;
    value->active = batch;
    return &value->packet;
}

void xl6XmqttPacketEndBatch(XL6XmqttPacket* value, const void* batch)
{
    if (value->active == batch) value->active = NULL;
}
