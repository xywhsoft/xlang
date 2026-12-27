/* The old mqtt interface accepts a subset of MQTT 3.1.1. Keep that policy here,
   with XMQTT responsible for the wire format and all packet validation. */
#include "xlang_xmqtt_compat.h"
#include <__xl_runtime/xl_clock.h>
#include <xl_foreign_net.h>
#include <__xl_runtime/xl6_native_handle.h>
#include <string.h>

static bool mqttError(xerrkind kind, const char* message)
{
    xrtSetErrorInfo(kind, "xrt.mqtt", 0, message);
    return false;
}

static bool packetError(void)
{
    if (xrtGetError() && xrtErrorKind(xrtGetError()) == XERR_MEMORY) return false;
    return mqttError(XERR_PROTOCOL, "mqtt: invalid MQTT 3.1.1 packet");
}

static bool inRange(int64_t number, int64_t minimum, int64_t maximum)
{
    return (number >= minimum && number <= maximum) ||
        mqttError(XERR_RANGE, "mqtt: argument is outside the protocol field range");
}

static void codecDefaults(xmqttcodecconfig* config)
{
    xmqttCodecConfigInit(config);
    config->MaxPacketBytes = XMQTT_PACKET_MAX_BYTES;
    config->MaxPayloadBytes = XMQTT_VARIABLE_MAX;
    config->MaxTopics = XMQTT_VARIABLE_MAX;
}

static xbuffer* encode311(xmqttpacket* packet)
{
    xmqttcodecconfig config;
    size_t size;
    codecDefaults(&config);
    if (!xmqttPacketSize311(packet, XMQTT_CLIENT_TO_SERVER, &config, &size)) {
        packetError();
        return NULL;
    }
    xbuffer* out = xrtBufferCreate();
    if (!out) return NULL;
    if (!xrtBufferResize(out, size) ||
        !xmqttPacketWrite311(out->Data, size, packet, XMQTT_CLIENT_TO_SERVER, &config, NULL)) {
        xrtBufferDestroy(out);
        return NULL;
    }
    return out;
}

void* xl6MqttConnectFrame(xstrview client, xstrview user, void* data, size_t size, int64_t keepalive, bool clean)
{
    xmqttpacket packet;
    if (!inRange(keepalive, 0, UINT16_MAX)) return NULL;
    if (size > UINT16_MAX || (size && !user.Size)) {
        mqttError(XERR_VALUE, "mqtt: password requires a username and at most 65535 bytes");
        return NULL;
    }
    if (!xmqttPacketInit(XMQTT_PACKET_CONNECT, &packet)) return NULL;
    xmqttconnectpacket* connect = &packet.Body.Connect;
    connect->ClientId = client;
    connect->CleanStart = clean;
    connect->KeepAlive = (uint16)keepalive;
    if (user.Size) {
        connect->HasUsername = true;
        connect->Username = user;
    }
    if (size) {
        connect->HasPassword = true;
        connect->Password = (xbytesview){data, size};
    }
    return encode311(&packet);
}

void* xl6MqttConnectText(xstrview client, xstrview user, xstrview pass, int64_t keepalive, bool clean)
{
    return xl6MqttConnectFrame(client, user, (void*)pass.Data, pass.Size, keepalive, clean);
}

static bool preparePublish(xmqttpacket* packet, int64_t qos, xstrview topic, xbytesview payload, int64_t id, bool retain, bool dup)
{
    if (!inRange(qos, 0, 1) || !inRange(id, 0, UINT16_MAX)) return false;
    if (!xmqttPacketInit(XMQTT_PACKET_PUBLISH, packet)) return false;
    packet->Flags = (uint8)((qos << 1) | (dup ? 8 : 0) | (retain ? 1 : 0));
    packet->Identifier = (uint16)id;
    packet->Body.Publish = (xmqttpublishpacket){topic, payload};
    return true;
}

void* xl6MqttPublishFrame(int64_t qos, xstrview topic, const void* data, size_t size, int64_t id, bool retain, bool dup)
{
    xmqttpacket packet;
    if (!preparePublish(&packet, qos, topic, (xbytesview){data, size}, id, retain, dup)) return NULL;
    return encode311(&packet);
}

int xl6MqttPublishSize(int64_t qos, xstrview topic, xbytesview payload, int64_t id, bool retain, bool dup, size_t* size)
{
    xmqttpacket packet;
    xmqttcodecconfig config;
    if (!preparePublish(&packet, qos, topic, payload, id, retain, dup)) return false;
    codecDefaults(&config);
    return xmqttPacketSize311(&packet, XMQTT_CLIENT_TO_SERVER, &config, size);
}

int xl6MqttPublishInto(void* output, size_t capacity, int64_t qos, xstrview topic, xbytesview payload, int64_t id, bool retain, bool dup, size_t* written)
{
    xmqttpacket packet;
    xmqttcodecconfig config;
    if (!preparePublish(&packet, qos, topic, payload, id, retain, dup)) return false;
    codecDefaults(&config);
    return xmqttPacketWrite311(output, capacity, &packet, XMQTT_CLIENT_TO_SERVER, &config, written);
}

void* xl6MqttPublishText(int64_t qos, xstrview topic, xstrview text, int64_t id, bool retain, bool dup)
{
    return xl6MqttPublishFrame(qos, topic, text.Data, text.Size, id, retain, dup);
}

void* xl6MqttPuback(int64_t id)
{
    xmqttpacket packet;
    if (!inRange(id, 1, UINT16_MAX) || !xmqttPacketInit(XMQTT_PACKET_PUBACK, &packet)) return NULL;
    packet.Identifier = (uint16)id;
    return encode311(&packet);
}

void* xl6MqttSubscribe(int64_t id, xstrview topic, int64_t qos)
{
    xmqttpacket packet;
    if (!inRange(id, 1, UINT16_MAX) || !inRange(qos, 0, 1)) return NULL;
    if (!xmqttPacketInit(XMQTT_PACKET_SUBSCRIBE, &packet)) return NULL;
    xmqttsubscription entry = {topic, (uint8)qos};
    packet.Identifier = (uint16)id;
    packet.Body.Topics = (xmqttsubscriptionlist){&entry, 1};
    return encode311(&packet);
}

void* xl6MqttPing(void)
{
    xmqttpacket packet;
    return xmqttPacketInit(XMQTT_PACKET_PINGREQ, &packet) ? encode311(&packet) : NULL;
}

void* xl6MqttDisconnect(void)
{
    xmqttpacket packet;
    return xmqttPacketInit(XMQTT_PACKET_DISCONNECT, &packet) ? encode311(&packet) : NULL;
}

/* Frame inspection accepts an incomplete payload. Parsing requires exactly one
   message, whereas a stream may have already received the following message. */
static xmqttwirestatus inspect311(xbytesview wire, xmqttfixedheader* header)
{
    xmqttwireconfig config;
    xmqttWireConfigInit(&config);
    config.Version = XMQTT_VERSION_311;
    config.MaxPacketBytes = XMQTT_PACKET_MAX_BYTES;
    *header = (xmqttfixedheader){0};
    /* Legacy frameSize waits for the end of Remaining Length before it
       reports bad flags. A fourth continuation byte is already an error. */
    if (wire.Size < 5) {
        size_t i = 1;
        while (i < wire.Size && (wire.Data[i] & 128u)) ++i;
        if (i >= wire.Size) return XMQTT_WIRE_MORE;
    }
    xmqttwirestatus status = xmqttHeaderRead(wire, &config, header);
    if (status == XMQTT_WIRE_MORE) return status;
    if (status != XMQTT_WIRE_DONE) {
        packetError();
        return XMQTT_WIRE_ERROR;
    }
    size_t n = header->RemainingLength;
    bool supported = false;
    switch (header->Type) {
    case XMQTT_PACKET_CONNECT: supported = n >= 12; break;
    case XMQTT_PACKET_CONNACK:
    case XMQTT_PACKET_PUBACK: supported = n == 2; break;
    case XMQTT_PACKET_PUBLISH:
        supported = !(header->Flags & 4u) && n >= ((header->Flags & 2u) ? 5u : 3u);
        break;
    case XMQTT_PACKET_SUBSCRIBE: supported = n >= 6; break;
    case XMQTT_PACKET_SUBACK: supported = n >= 3; break;
    case XMQTT_PACKET_PINGREQ:
    case XMQTT_PACKET_PINGRESP:
    case XMQTT_PACKET_DISCONNECT: supported = !n; break;
    default: break;
    }
    if (!supported) {
        mqttError(XERR_PROTOCOL, "mqtt: unsupported control type, QoS or length");
        return XMQTT_WIRE_ERROR;
    }
    return wire.Size < header->PacketBytes ? XMQTT_WIRE_MORE : XMQTT_WIRE_DONE;
}

int64_t xl6MqttFrameSize(void* data, size_t size)
{
    xmqttfixedheader header;
    if (inspect311((xbytesview){data, size}, &header) == XMQTT_WIRE_ERROR) return -1;
    return (int64_t)header.PacketBytes;
}

static bool put(xvalue* object, const char* key, xvalue* value)
{
    return xrtValueObjectSetNew(object, xrtStrView(key), value);
}

static xvalue* binaryText(xbytesview bytes)
{
    return xrtValueString((xstrview){(const char*)bytes.Data, bytes.Size});
}

static bool listFields(xvalue* obj, const xmqttpacket* packet)
{
    bool ack = packet->Type == XMQTT_PACKET_SUBACK;
    if (!put(obj, "packetId", xrtValueInt(packet->Identifier))) return false;
    xvalue* values = xrtValueArray();
    if (!values) return false;
    size_t count = ack ? packet->Body.Reasons.Size : packet->Body.Topics.Count;
    for (size_t i = 0; i < count; ++i) {
        xvalue* item;
        if (ack) {
            item = xrtValueInt(packet->Body.Reasons.Data[i]);
        } else {
            const xmqttsubscription* entry = &packet->Body.Topics.Data[i];
            if (entry->Options > 1) {
                mqttError(XERR_UNSUPPORTED, "mqtt: only QoS 0/1 subscriptions are supported");
                goto fail;
            }
            item = xrtValueObject();
            if (!item || !put(item, "topic", xrtValueString(entry->Filter)) ||
                !put(item, "qos", xrtValueInt(entry->Options))) {
                xrtValueRelease(item);
                goto fail;
            }
        }
        if (!item || !xrtValueArrayAppendNew(values, item)) goto fail;
    }
    return put(obj, ack ? "granted" : "subscriptions", values);
fail:
    xrtValueRelease(values);
    return false;
}

static bool packetFields(xvalue* obj, const xmqttpacket* packet, const xmqttfixedheader* header)
{
    if (!put(obj, "type", xrtValueInt(packet->Type)) ||
        !put(obj, "remaining", xrtValueInt(header->RemainingLength))) return false;
    switch (packet->Type) {
    case XMQTT_PACKET_CONNECT: {
        const xmqttconnectpacket* connect = &packet->Body.Connect;
        if (connect->HasWill) return mqttError(XERR_UNSUPPORTED, "mqtt: Will messages are not supported");
        return put(obj, "clientId", xrtValueString(connect->ClientId)) &&
            put(obj, "cleanSession", xrtValueBool(connect->CleanStart)) &&
            put(obj, "keepalive", xrtValueInt(connect->KeepAlive)) &&
            put(obj, "username", xrtValueString(connect->Username)) &&
            put(obj, "password", binaryText(connect->Password));
    }
    case XMQTT_PACKET_CONNACK:
        return put(obj, "returnCode", xrtValueInt(packet->Reason)) &&
            put(obj, "sessionPresent", xrtValueInt(packet->SessionPresent));
    case XMQTT_PACKET_PUBLISH:
        return put(obj, "topic", xrtValueString(packet->Body.Publish.Topic)) &&
            put(obj, "payload", binaryText(packet->Body.Publish.Payload)) &&
            put(obj, "qos", xrtValueInt((packet->Flags >> 1) & 3u)) &&
            put(obj, "retain", xrtValueBool((packet->Flags & 1u) != 0)) &&
            put(obj, "dup", xrtValueBool((packet->Flags & 8u) != 0)) &&
            (!packet->Identifier || put(obj, "packetId", xrtValueInt(packet->Identifier)));
    case XMQTT_PACKET_PUBACK:
        return put(obj, "packetId", xrtValueInt(packet->Identifier));
    case XMQTT_PACKET_SUBSCRIBE:
    case XMQTT_PACKET_SUBACK:
        return listFields(obj, packet);
    default:
        return true;
    }
}

/* Topic scratch belongs to one read. Grow only after a parse actually runs out
   of entries, so an invalid long header cannot determine allocation size. */
static xvalue* parse311(xbytesview wire)
{
    xmqttfixedheader header;
    xmqttwirestatus status = inspect311(wire, &header);
    if (status == XMQTT_WIRE_ERROR) return NULL;
    if (status != XMQTT_WIRE_DONE || header.PacketBytes != wire.Size) {
        mqttError(XERR_PROTOCOL, "mqtt: expected exactly one complete packet");
        return NULL;
    }
    xmqttdirection sender = header.Type == XMQTT_PACKET_CONNACK || header.Type == XMQTT_PACKET_SUBACK ||
        header.Type == XMQTT_PACKET_PINGRESP ? XMQTT_SERVER_TO_CLIENT : XMQTT_CLIENT_TO_SERVER;
    xmqttcodecconfig config;
    xmqttsubscription local[8];
    xmqttcodecbuffers scratch = {NULL, 0, local, 8};
    xvalue* result = NULL;
    codecDefaults(&config);
    for (;;) {
        xmqttpacket packet;
        xmqttcodecissue issue = {0};
        xmqttcodecstatus rc = xmqttPacketRead311(wire, sender, &config, &scratch, &packet, &issue);
        if (rc == XMQTT_CODEC_DONE) {
            result = xrtValueObject();
            if (result && !packetFields(result, &packet, &header)) {
                xrtValueRelease(result);
                result = NULL;
            }
            break;
        }
        if (rc != XMQTT_CODEC_LOCAL_ERROR || issue.Error != XMQTT_CODEC_CAPACITY ||
            header.Type != XMQTT_PACKET_SUBSCRIBE || scratch.TopicCapacity >= wire.Size / 4u) {
            packetError();
            break;
        }
        if (xrtGetError() && xrtErrorKind(xrtGetError()) == XERR_MEMORY) break;
        xrtClearError();
        size_t capacity = scratch.TopicCapacity * 2u;
        if (capacity > wire.Size / 4u) capacity = wire.Size / 4u;
        xmqttsubscription* topics = xrtCalloc(capacity, sizeof(*topics));
        if (!topics) break;
        if (scratch.Topics != local) xrtFree(scratch.Topics);
        scratch.Topics = topics;
        scratch.TopicCapacity = capacity;
    }
    if (scratch.Topics != local) xrtFree(scratch.Topics);
    return result;
}

xvalue* xl6MqttParse(void* data, size_t size)
{
    xvalue* result = parse311((xbytesview){data, size});
    return result ? result : xrtValueNull();
}

static bool payload311(const void* data, size_t size, xbytesview* payload)
{
    xmqttfixedheader header;
    xbytesview wire = {data, size};
    xmqttpacket packet;
    xmqttcodecconfig config;
    codecDefaults(&config);
    if (inspect311(wire, &header) != XMQTT_WIRE_DONE || header.PacketBytes != size ||
        header.Type != XMQTT_PACKET_PUBLISH ||
        xmqttPacketRead311(wire, XMQTT_CLIENT_TO_SERVER, &config, NULL, &packet, NULL) != XMQTT_CODEC_DONE) {
        return packetError();
    }
    *payload = packet.Body.Publish.Payload;
    return true;
}

int xl6MqttPayloadRange(const void* data, size_t size, XL6XmqttByteRange* range)
{
    xbytesview payload;
    if (!payload311(data, size, &payload)) return 0;
    /* The payload ends at the frame boundary, even for an empty PUBLISH. */
    *range = (XL6XmqttByteRange){size - payload.Size, payload.Size};
    return 1;
}

int xl6MqttPayloadInto(void* output, size_t capacity, const void* data, size_t size, size_t* written)
{
    xbytesview payload;
    if (!payload311(data, size, &payload)) return 0;
    if (output == data)
        return mqttError(XERR_ARGUMENT, "mqtt: payload output must differ from the input frame");
    if (payload.Size > capacity)
        return mqttError(XERR_RANGE, "mqtt: output is too short for the PUBLISH payload");
    if (payload.Size) memmove(output, payload.Data, payload.Size);
    *written = payload.Size;
    return 1;
}

void* xl6MqttPayload(void* data, size_t size)
{
    xbytesview payload;
    if (!payload311(data, size, &payload)) return NULL;
    return xrtBufferFrom(payload);
}

/* Keep one absolute deadline for the whole operation. The TCP visitor holds the
   stream only for this synchronous call. No transport escapes into a packet. */
typedef struct mqttExchange {
    xbytesview outgoing;
    size_t limit;
    XL6_DeadlineV1 deadline;
    xcancel* cancel;
    xbuffer* incoming;
    xvalue* ack;
} mqttExchange;

static void abortStream(xnetstream* stream)
{
    xerror* error = xrtTakeError();
    (void)xrtNetStreamAbort(stream);
    xrtSetErrorTake(error);
}

static bool ready(const mqttExchange* job)
{
    if (xrtCancelRequested(job->cancel)) return mqttError(XERR_CANCELLED, "mqtt: operation cancelled");
    if (xl6DeadlineExpiredV1(job->deadline)) return mqttError(XERR_TIMEOUT, "mqtt: deadline expired");
    return true;
}

static bool sendOne(xnetstream* stream, void* raw)
{
    mqttExchange* job = raw;
    xbytesview wire = job->outgoing;
    xmqttfixedheader header;
    if (inspect311(wire, &header) != XMQTT_WIRE_DONE || header.PacketBytes != wire.Size)
        return packetError();
    size_t limit = xrtNetStreamWriteLimit(stream);
    if (!limit) return mqttError(XERR_STATE, "mqtt: stream has no send capacity");

    size_t pos = 0;
    while (pos < wire.Size) {
        if (!ready(job)) goto failed;
        size_t count = wire.Size - pos;
        if (count > limit) count = limit;
        xnetresult result = xrtNetStreamSend(stream, wire.Data + pos, count);
        if (result == XNET_RESULT_OK) pos += count;
        else if (result != XNET_RESULT_AGAIN) {
            if (result != XNET_RESULT_ERROR) mqttError(XERR_IO, "mqtt: stream closed during send");
            goto failed;
        }
        if (!xrtNetStreamWait(stream, XNET_STREAM_WAIT_DRAIN,
                              xl6DeadlineRemainingMillisecondsV1(job->deadline), job->cancel)) goto failed;
    }
    return true;
failed:
    if (pos) abortStream(stream);
    return false;
}

static bool receiveOne(xnetstream* stream, void* raw)
{
    mqttExchange* job = raw;
    if (!ready(job)) return false;
    xbuffer* frame = job->incoming = xrtBufferCreate();
    if (!frame || !xrtBufferReserve(frame, 5)) return false;

    /* A wait without a single byte consumed can be retried. A cancelled read
       may have consumed bytes, so abort the stream once a read is admitted. */
    if (!xrtNetStreamWaitAvailable(stream, 1, xl6DeadlineRemainingMillisecondsV1(job->deadline), job->cancel))
        return false;
    size_t total = 0;
    bool started = false;
    for (;;) {
        if (!ready(job)) goto failed;
        size_t count = total ? total - frame->Size : 1;
        started = true;
        xnetbytes* bytes = xrtNetStreamRecv(stream, count,
            xl6DeadlineRemainingMillisecondsV1(job->deadline), job->cancel);
        if (!bytes) goto failed;
        xbytesview part = xrtNetBytesView(bytes);
        if (!part.Size || part.Size > count) {
            xrtNetBytesDestroy(bytes);
            mqttError(XERR_PROTOCOL, "mqtt: stream ended inside a packet");
            goto failed;
        }
        memcpy(frame->Data + frame->Size, part.Data, part.Size);
        frame->Size += part.Size;
        xrtNetBytesDestroy(bytes);
        if (!total) {
            xmqttfixedheader header;
            if (inspect311(xrtBufferView(frame), &header) == XMQTT_WIRE_ERROR) goto failed;
            total = header.PacketBytes;
            if (total > job->limit) {
                mqttError(XERR_RANGE, "mqtt: packet exceeds receive limit");
                goto failed;
            }
            if (total && !xrtBufferReserve(frame, total)) goto failed;
        }
        if (frame->Size == total) return true;
    }
failed:
    if (started) abortStream(stream);
    return false;
}

static bool handshake311(xnetstream* stream, void* raw)
{
    mqttExchange* job = raw;
    if (!sendOne(stream, raw)) return false;
    if (!receiveOne(stream, raw)) goto failed;
    xbytesview wire = xrtBufferView(job->incoming);
    xmqttfixedheader header;
    if (inspect311(wire, &header) != XMQTT_WIRE_DONE || header.Type != XMQTT_PACKET_CONNACK ||
        wire.Data[header.HeaderBytes] || wire.Data[header.HeaderBytes + 1u]) {
        mqttError(XERR_PROTOCOL, "mqtt: connection rejected or invalid CONNACK");
        goto failed;
    }
    job->ack = parse311(wire);
    if (job->ack) return true;
failed:
    abortStream(stream);
    return false;
}

static bool exchange(xvalue* owner, xvalue* token, int64_t timeout,
                     XL6_ForeignTcpVisitV1 visit, mqttExchange* job)
{
    if (!inRange(timeout, -1, INT32_MAX)) return false;
    job->deadline = timeout == -1 ? XL6_DEADLINE_NEVER : xl6DeadlineAfterMillisecondsV1((uint64_t)timeout);
    if (!token || xrtValueType(token) == XVALUE_NULL) return xl6ForeignTcpVisitV1(owner, visit, job);
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(xrtValueObjectGet(token, XRT_STR_LITERAL("handle")),
        xl6CancellationTokenHandlePolicyV1Get(), XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return false;
    job->cancel = access.raw;
    bool ok = xl6ForeignTcpVisitV1(owner, visit, job);
    xerror* error = ok ? NULL : xrtTakeError();
    if (!xl6NativeHandleAccessEndV1(&access)) ok = false;
    if (error) xrtSetErrorTake(error);
    return ok;
}

bool xl6MqttSend(xvalue* owner, void* data, size_t size, int64_t timeout, xvalue* token)
{
    mqttExchange job = {0};
    job.outgoing = (xbytesview){data, size};
    return exchange(owner, token, timeout, sendOne, &job);
}

void* xl6MqttReceive(xvalue* owner, int64_t limit, int64_t timeout, xvalue* token)
{
    if (!inRange(limit, 2, XMQTT_PACKET_MAX_BYTES)) return NULL;
    mqttExchange job = {0};
    job.limit = (size_t)limit;
    if (exchange(owner, token, timeout, receiveOne, &job)) return job.incoming;
    xerror* error = xrtTakeError();
    xrtBufferDestroy(job.incoming);
    xrtSetErrorTake(error);
    return NULL;
}

xvalue* xl6MqttHandshake(xvalue* owner, xstrview client, xstrview user, xstrview pass,
                         int64_t keepalive, int64_t timeout, xvalue* token)
{
    xbuffer* frame = xl6MqttConnectText(client, user, pass, keepalive, true);
    if (!frame) return xrtValueNull();
    mqttExchange job = {0};
    job.outgoing = xrtBufferView(frame);
    job.limit = 7;
    bool ok = exchange(owner, token, timeout, handshake311, &job);
    xerror* error = ok ? NULL : xrtTakeError();
    xrtBufferDestroy(frame);
    xrtBufferDestroy(job.incoming);
    if (ok) return job.ack;
    xrtValueRelease(job.ack);
    xrtSetErrorTake(error);
    return xrtValueNull();
}
