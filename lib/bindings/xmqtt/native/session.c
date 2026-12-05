#include "xmqtt_session_internal.h"

struct XL6XmqttSessionSlot {
    xatomic32 busy;
    const xmqttsessionpacket* packet;
    xmqttsessionframe frame;
};

static bool sessionError(xerrkind kind, cstr message)
{
    xmqttsessionstatus status = kind == XERR_STATE ? XMQTT_SESSION_STATE_ERROR :
        kind == XERR_RANGE ? XMQTT_SESSION_RESTRICTED : XMQTT_SESSION_ERROR;
    xrtSetErrorInfo(kind, "xrt.mqtt", 6001 - status, message);
    return false;
}

static bool enter(xatomic32* busy)
{
    return xrtAtomic32Exchange(busy, 1, XMEMORY_ACQUIRE) == 0 ||
        sessionError(XERR_STATE, "MQTT session or packet slot is busy");
}

static void leave(xatomic32* busy)
{
    xrtAtomic32Store(busy, 0, XMEMORY_RELEASE);
}

static bool destroySession(void* raw)
{
    XL6XmqttSession* value = raw;
    if (value->native && !xmqttSessionDestroy(value->native)) return false;
    xrtErrorFree(value->error);
    xrtFree(value);
    return true;
}

void xl6XmqttSessionRollback(XL6XmqttSession* value)
{
    (void)destroySession(value);
}

const XL6_ForeignViewDescriptorV1 xl6XmqttSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.session", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySession, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XmqttSessionDefaults(XL6XmqttSessionConfig* output)
{
    xmqttsessionconfig config;
    if (!xmqttSessionConfigInit(&config)) return 0;
    *output = (XL6XmqttSessionConfig){config.Size, config.Version, config.Codec,
        config.MaxOutgoing, config.MaxIncoming, config.MaxBytes};
    return 1;
}

XL6XmqttSession* xl6XmqttSessionAllocate(void)
{
    XL6XmqttSession* value = xrtCalloc(1, sizeof(*value));
    if (value) {
        xrtAtomic32Init(&value->busy, 0);
        xrtAtomic32Init(&value->clientBorrowed, 0);
        xrtAtomic32Init(&value->identityReads, 0);
    }
    return value;
}

xmqttsessionconfig xl6XmqttSessionNativeConfig(const XL6XmqttSessionConfig* config, xbytesview clientId)
{
    return (xmqttsessionconfig){config->Size, config->Version, {(cstr)clientId.Data, clientId.Size},
        config->Codec, config->MaxOutgoing, config->MaxIncoming, config->MaxBytes};
}

int xl6XmqttSessionCreate(const XL6XmqttSessionConfig* config, xbytesview clientId, XL6XmqttSession** output)
{
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    if (!value) return -1;
    xmqttsessionconfig prepared = xl6XmqttSessionNativeConfig(config, clientId);
    if (!xmqttSessionCreate(&prepared, &value->native)) {
        xrtFree(value);
        return -1;
    }
    *output = value;
    return 0;
}

int xl6XmqttSessionCreateUnassigned(const XL6XmqttSessionConfig* config, size_t maxClientIdBytes, XL6XmqttSession** output)
{
    XL6XmqttSession* value = xl6XmqttSessionAllocate();
    if (!value) return -1;
    xmqttsessionconfig prepared = xl6XmqttSessionNativeConfig(config, (xbytesview){0});
    if (!xmqttSessionCreateUnassigned(&prepared, maxClientIdBytes, &value->native)) {
        xrtFree(value);
        return -1;
    }
    *output = value;
    return 0;
}

static bool beginSessionRead(XL6XmqttSession* value)
{
    uint32 reads = xrtAtomic32Load(&value->identityReads, XMEMORY_ACQUIRE);
    while (reads < UINT32_MAX - 1) {
        if (xrtAtomic32CompareExchange(&value->identityReads, &reads, reads + 1, XMEMORY_ACQUIRE, XMEMORY_ACQUIRE))
            return true;
    }
    return sessionError(XERR_STATE, "MQTT session is transferring or was transferred");
}

static void endSessionRead(XL6XmqttSession* value)
{
    xrtAtomic32FetchSub(&value->identityReads, 1, XMEMORY_RELEASE);
}

int xl6XmqttSessionInfo(XL6XmqttSession* value, xmqttsessioninfo* output)
{
    if (!beginSessionRead(value)) return 0;
    bool ok = xmqttSessionInfo(value->native, output);
    endSessionRead(value);
    return ok;
}

xvalue* xl6XmqttSessionClientId(XL6XmqttSession* value)
{
    if (!beginSessionRead(value)) return NULL;
    xstrview id = {0};
    xvalue* copy = xmqttSessionClientId(value->native, &id) && id.Size ?
        xrtValueBytes((xbytesview){(cbytes)id.Data, id.Size}) : NULL;
    endSessionRead(value);
    return copy;
}

static bool prepareClose(XL6XmqttSession* value)
{
    if (!enter(&value->busy)) return false;
    if (xrtAtomic32Load(&value->clientBorrowed, XMEMORY_ACQUIRE)) {
        leave(&value->busy);
        return sessionError(XERR_STATE, "close the MQTT client before closing its session");
    }
    xmqttsessioninfo info;
    bool ok = !value->native || xmqttSessionInfo(value->native, &info);
    if (ok && value->native && info.Connected)
        ok = sessionError(XERR_STATE, "end the MQTT connection before closing the session");
    if (ok) value->closing = true;
    leave(&value->busy);
    return ok;
}

xmqttsession* xl6XmqttSessionClaimClient(XL6XmqttSession* value)
{
    if (!enter(&value->busy)) return NULL;
    xmqttsession* native = NULL;
    if (value->native && !value->closing && !xrtAtomic32Load(&value->clientBorrowed, XMEMORY_ACQUIRE)) {
        xrtAtomic32Store(&value->clientBorrowed, 1, XMEMORY_RELEASE);
        native = value->native;
    }
    leave(&value->busy);
    if (!native) sessionError(XERR_STATE, "MQTT session is closing or already owned by a client");
    return native;
}

void xl6XmqttSessionReleaseClient(XL6XmqttSession* value)
{
    xrtAtomic32Store(&value->clientBorrowed, 0, XMEMORY_RELEASE);
}

xmqttsession* xl6XmqttSessionTransferBegin(XL6XmqttSession* value)
{
    if (!enter(&value->busy)) return NULL;
    uint32 idle = 0;
    if (value->native && !value->closing && !xrtAtomic32Load(&value->clientBorrowed, XMEMORY_ACQUIRE) &&
        xrtAtomic32CompareExchange(&value->identityReads, &idle, UINT32_MAX, XMEMORY_ACQUIRE, XMEMORY_ACQUIRE))
        return value->native;
    leave(&value->busy);
    sessionError(XERR_STATE, "MQTT session transfer requires an idle, unclaimed Session");
    return NULL;
}

void xl6XmqttSessionTransferFinish(XL6XmqttSession* value, bool consumed)
{
    if (consumed) value->native = NULL;
    else xrtAtomic32Store(&value->identityReads, 0, XMEMORY_RELEASE);
    leave(&value->busy);
}

bool xl6XmqttSessionClose(XL6_ForeignView* view)
{
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(view, &call, NULL, 0)) return false;
    bool offline = prepareClose(call.raw);
    bool ended = xl6ForeignViewCallEndV1(&call);
    if (!offline) return false;
    /* The local close was accepted even when ending the view also reports an
     * independent retirement failure. Complete that close in either case. */
    bool closed = xl6ForeignViewCloseV1(view);
    return ended && closed;
}

static bool begin(XL6XmqttSession* value, xerror** previous)
{
    if (!enter(&value->busy)) return false;
    if (!value->native || value->closing) {
        leave(&value->busy);
        return sessionError(XERR_STATE, "MQTT session is closing or was transferred");
    }
    *previous = xrtTakeError();
    return true;
}

static int finish(XL6XmqttSession* value, xerror* previous, xmqttsessionstatus status)
{
    xrtErrorFree(value->error);
    value->error = xrtTakeError();
    value->failed = status < XMQTT_SESSION_EMPTY;
    leave(&value->busy);
    xrtSetErrorTake(previous);
    return status;
}

bool xl6XmqttSessionRaiseError(XL6XmqttSession* value)
{
    if (!enter(&value->busy)) return false;
    xerror* error = value->error;
    bool failed = value->failed;
    value->error = NULL;
    value->failed = false;
    leave(&value->busy);
    if (error) xrtSetErrorTake(error);
    return !failed;
}

int xl6XmqttSessionOpen(XL6XmqttSession* value, XL6XmqttPacket* connect, XL6XmqttPacket* ack, double now,
    XL6XmqttNegotiated* capture, XL6XmqttProperties* connectProperties, XL6XmqttProperties* ackProperties,
    XL6XmqttProperties* will)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    XL6XmqttPacketLoan first, second;
    if (!xl6XmqttPacketBorrowDescriptor(connect, &first)) return finish(value, previous, status);
    if (connect == ack) second = first;
    if (connect == ack || xl6XmqttPacketBorrowDescriptor(ack, &second)) {
        XL6XmqttPropertyLoans properties = {0};
        xmqttpacket preparedConnect, preparedAck;
        const xmqttpacket* request = xl6XmqttWithProperties(first.descriptor, connectProperties, will, &properties, &preparedConnect);
        const xmqttpacket* reply = request ? xl6XmqttWithProperties(second.descriptor, ackProperties, NULL, &properties, &preparedAck) : NULL;
        XL6XmqttNegotiationCapture prepared = {0};
        if (reply && (!capture || xl6XmqttPrepareCapture(&prepared, capture, &first, &second, connectProperties, ackProperties))) {
            xmqttnegotiated peer;
            status = xmqttSessionOpen(value->native, request, reply, now, &peer);
            if (capture) {
                bool committed = status == XMQTT_SESSION_DONE || status == XMQTT_SESSION_RESET || status == XMQTT_SESSION_REJECTED;
                xl6XmqttFinishCapture(&prepared, committed ? &peer : NULL, &first, &second, connectProperties, ackProperties);
            }
        }
        xl6XmqttEndPropertyLoans(&properties);
        if (connect != ack) xl6XmqttPacketEndDescriptor(ack);
    }
    xl6XmqttPacketEndDescriptor(connect);
    return finish(value, previous, status);
}

int xl6XmqttSessionEnd(XL6XmqttSession* value, double now, XL6XmqttPacket* disconnect, XL6XmqttProperties* properties)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    XL6XmqttPacketLoan loan;
    if (!disconnect) {
        if (properties) sessionError(XERR_ARGUMENT, "DISCONNECT properties require an MQTT DISCONNECT packet");
        else status = xmqttSessionEnd(value->native, NULL, now);
    } else if (xl6XmqttPacketBorrowDescriptor(disconnect, &loan)) {
        XL6XmqttPropertyLoans loans = {0};
        xmqttpacket prepared;
        const xmqttpacket* descriptor = xl6XmqttWithProperties(loan.descriptor, properties, NULL, &loans, &prepared);
        if (descriptor) status = xmqttSessionEnd(value->native, descriptor, now);
        xl6XmqttEndPropertyLoans(&loans);
        xl6XmqttPacketEndDescriptor(disconnect);
    }
    return finish(value, previous, status);
}

int xl6XmqttSessionExpire(XL6XmqttSession* value, double now)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionExpire(value->native, now));
}

int xl6XmqttSessionReset(XL6XmqttSession* value)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionReset(value->native));
}

static void replaceSlot(XL6XmqttSessionSlot* slot, const xmqttsessionpacket* packet, xmqttsessionframe frame)
{
    xmqttSessionPacketRelease(slot->packet);
    slot->packet = packet;
    slot->frame = frame;
}

int xl6XmqttSessionPublish(XL6XmqttSession* value, XL6XmqttPacket* packet, XL6XmqttSessionSlot* output,
    XL6XmqttProperties* properties)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    if (output && !enter(&output->busy)) return finish(value, previous, XMQTT_SESSION_STATE_ERROR);
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    XL6XmqttPacketLoan loan;
    if (xl6XmqttPacketBorrowDescriptor(packet, &loan)) {
        XL6XmqttPropertyLoans loans = {0};
        xmqttpacket prepared;
        const xmqttpacket* descriptor = xl6XmqttWithProperties(loan.descriptor, properties, NULL, &loans, &prepared);
        if (descriptor) {
            const xmqttsessionpacket* published;
            status = xmqttSessionPublish(value->native, descriptor, &published);
            if (status == XMQTT_SESSION_DONE) {
                if (output) replaceSlot(output, published, (xmqttsessionframe){0});
                else xmqttSessionPacketRelease(published);
            }
        }
        xl6XmqttEndPropertyLoans(&loans);
        xl6XmqttPacketEndDescriptor(packet);
    }
    if (output) leave(&output->busy);
    return finish(value, previous, status);
}

int xl6XmqttSessionNext(XL6XmqttSession* value, XL6XmqttSessionSlot* output)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    if (!enter(&output->busy)) return finish(value, previous, XMQTT_SESSION_STATE_ERROR);
    xmqttsessionframe frame;
    xmqttsessionstatus status = xmqttSessionNext(value->native, &frame);
    if (status == XMQTT_SESSION_DONE) replaceSlot(output, frame.Packet, frame);
    leave(&output->busy);
    return finish(value, previous, status);
}

static bool hasFrame(const XL6XmqttSessionSlot* slot)
{
    return slot->frame.Size || sessionError(XERR_STATE, "MQTT packet slot has no selected frame");
}

int xl6XmqttSessionSent(XL6XmqttSession* value, XL6XmqttSessionSlot* frame)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    if (!enter(&frame->busy)) return finish(value, previous, XMQTT_SESSION_STATE_ERROR);
    xmqttsessionstatus status = hasFrame(frame) ? xmqttSessionSent(value->native, &frame->frame) : XMQTT_SESSION_STATE_ERROR;
    leave(&frame->busy);
    return finish(value, previous, status);
}

int xl6XmqttSessionAcknowledge(XL6XmqttSession* value, XL6XmqttPacket* ack, XL6XmqttProperties* properties)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    xmqttsessionstatus status = XMQTT_SESSION_ERROR;
    XL6XmqttPacketLoan loan;
    if (xl6XmqttPacketBorrowDescriptor(ack, &loan)) {
        XL6XmqttPropertyLoans loans = {0};
        xmqttpacket prepared;
        const xmqttpacket* descriptor = xl6XmqttWithProperties(loan.descriptor, properties, NULL, &loans, &prepared);
        if (descriptor) status = xmqttSessionAcknowledge(value->native, descriptor);
        xl6XmqttEndPropertyLoans(&loans);
        xl6XmqttPacketEndDescriptor(ack);
    }
    return finish(value, previous, status);
}

int xl6XmqttSessionReceivePrepare(XL6XmqttSession* value, uint16 identifier)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionReceivePrepare(value->native, identifier));
}

int xl6XmqttSessionReceiveCommit(XL6XmqttSession* value, uint16 identifier)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionReceiveCommit(value->native, identifier));
}

int xl6XmqttSessionReceiveAbort(XL6XmqttSession* value, uint16 identifier)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionReceiveAbort(value->native, identifier));
}

void xl6XmqttSessionReceiveRelease(XL6XmqttSession* value, uint16 identifier, XL6XmqttSessionRelease* output)
{
    *output = (XL6XmqttSessionRelease){.Status = XMQTT_SESSION_STATE_ERROR};
    xerror* previous;
    if (!begin(value, &previous)) return;
    xmqttsessionstatus status = xmqttSessionReceiveRelease(value->native, identifier, &output->Reason);
    output->Status = finish(value, previous, status);
    output->HasReason = status == XMQTT_SESSION_DONE || status == XMQTT_SESSION_EMPTY;
}

int xl6XmqttSessionReceiveComplete(XL6XmqttSession* value, uint16 identifier)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    return finish(value, previous, xmqttSessionReceiveComplete(value->native, identifier));
}

int xl6XmqttSessionMeasureImage(XL6XmqttSession* value, const XL6XmqttSessionImageConfig* config, xbytesview binding, size_t* bytes)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    xmqttsessionimageconfig prepared = xl6XmqttSessionImageNativeConfig(config, binding);
    return finish(value, previous, xmqttSessionImageSize(value->native, &prepared, bytes));
}

int xl6XmqttSessionWriteImage(XL6XmqttSession* value, const XL6XmqttSessionImageConfig* config, xbytesview binding,
    void* buffer, size_t capacity, size_t* bytes)
{
    xerror* previous;
    if (!begin(value, &previous)) return XMQTT_SESSION_STATE_ERROR;
    xmqttsessionimageconfig prepared = xl6XmqttSessionImageNativeConfig(config, binding);
    return finish(value, previous, xmqttSessionImageWrite(value->native, &prepared, buffer, capacity, bytes));
}

void xl6XmqttSessionSlotRollback(XL6XmqttSessionSlot* slot)
{
    xmqttSessionPacketRelease(slot->packet);
    xrtFree(slot);
}

static bool destroySlot(void* raw)
{
    xl6XmqttSessionSlotRollback(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttSessionSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.session_slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySlot, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6XmqttSessionSlotOpen(XL6XmqttSessionSlot** output)
{
    XL6XmqttSessionSlot* slot = xrtCalloc(1, sizeof(*slot));
    if (!slot) return -1;
    xrtAtomic32Init(&slot->busy, 0);
    *output = slot;
    return 0;
}

bool xl6XmqttSessionSlotClear(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return false;
    replaceSlot(slot, NULL, (xmqttsessionframe){0});
    leave(&slot->busy);
    return true;
}

static bool hasPacket(const XL6XmqttSessionSlot* slot)
{
    return slot->packet || sessionError(XERR_STATE, "MQTT packet slot is empty");
}

bool xl6XmqttSessionSlotRetain(XL6XmqttSessionSlot* slot, XL6XmqttSessionSlot* output)
{
    if (slot == output) return sessionError(XERR_ARGUMENT, "retaining an MQTT packet requires a distinct slot");
    if (!enter(&slot->busy)) return false;
    bool ok = false;
    if (hasPacket(slot) && enter(&output->busy)) {
        ok = xmqttSessionPacketRetain(slot->packet);
        if (ok) replaceSlot(output, slot->packet, slot->frame);
        leave(&output->busy);
    }
    leave(&slot->busy);
    return ok;
}

int xl6XmqttSessionSlotInfo(XL6XmqttSessionSlot* slot, xmqttsessionpacketinfo* output)
{
    if (!enter(&slot->busy)) return 0;
    bool ok = hasPacket(slot) && xmqttSessionPacketInfo(slot->packet, output);
    leave(&slot->busy);
    return ok;
}

int xl6XmqttSessionSlotFrameInfo(XL6XmqttSessionSlot* slot, XL6XmqttSessionFrameInfo* output)
{
    if (!enter(&slot->busy)) return 0;
    const xmqttsessionframe* frame = &slot->frame;
    bool ok = hasFrame(slot);
    if (ok) *output = (XL6XmqttSessionFrameInfo){frame->Size, frame->Generation, frame->Type, frame->Identifier,
        frame->Prefix.Size, frame->Tail.Size, frame->Selection};
    leave(&slot->busy);
    return ok;
}

int xl6XmqttSessionSlotPacketInfo(XL6XmqttSessionSlot* slot, XL6XmqttPacketInfo* output)
{
    if (!enter(&slot->busy)) return 0;
    const xmqttpacket* packet = xmqttSessionPacket(slot->packet);
    if (hasPacket(slot)) *output = (XL6XmqttPacketInfo){packet->Type, packet->Flags, packet->Identifier,
        packet->Reason, packet->SessionPresent, packet->Properties.Count, {0, packet->Wire.Size}};
    leave(&slot->busy);
    return packet != NULL;
}

static const xmqttproperty* slotProperty(const XL6XmqttSessionSlot* slot, size_t index)
{
    if (!hasPacket(slot)) return NULL;
    const xmqttpacket* packet = xmqttSessionPacket(slot->packet);
    if (index < packet->Properties.Count) return &packet->Properties.Data[index];
    sessionError(XERR_RANGE, "MQTT session packet property index is out of range");
    return NULL;
}

int xl6XmqttSessionSlotProperty(XL6XmqttSessionSlot* slot, size_t index, XL6XmqttProperty* output)
{
    if (!enter(&slot->busy)) return 0;
    const xmqttproperty* property = slotProperty(slot, index);
    if (property) xl6XmqttProjectProperty(property, xmqttSessionPacket(slot->packet)->Wire, output);
    leave(&slot->busy);
    return property != NULL;
}

static xvalue* copySlotProperty(XL6XmqttSessionSlot* slot, size_t index, bool second)
{
    if (!enter(&slot->busy)) return NULL;
    const xmqttproperty* property = slotProperty(slot, index);
    xvalue* value = NULL;
    if (property) {
        xbytesview view = xl6XmqttPropertyField(property, second);
        value = view.Data ? xrtValueBytes(view) : xrtValueNull();
    }
    leave(&slot->busy);
    return value;
}

xvalue* xl6XmqttSessionSlotCopyPropertyFirst(XL6XmqttSessionSlot* slot, size_t index)
{
    return copySlotProperty(slot, index, false);
}

xvalue* xl6XmqttSessionSlotCopyPropertySecond(XL6XmqttSessionSlot* slot, size_t index)
{
    return copySlotProperty(slot, index, true);
}

xvalue* xl6XmqttSessionSlotCopyTopic(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return NULL;
    xvalue* value = NULL;
    if (hasPacket(slot)) {
        xstrview topic = xmqttSessionPacket(slot->packet)->Body.Publish.Topic;
        value = xrtValueBytes((xbytesview){(cbytes)topic.Data, topic.Size});
    }
    leave(&slot->busy);
    return value;
}

xvalue* xl6XmqttSessionSlotCopyPayload(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return NULL;
    xvalue* value = hasPacket(slot) ? xrtValueBytes(xmqttSessionPacket(slot->packet)->Body.Publish.Payload) : NULL;
    leave(&slot->busy);
    return value;
}

xvalue* xl6XmqttSessionSlotCopyWire(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return NULL;
    xvalue* value = hasPacket(slot) ? xrtValueBytes(xmqttSessionPacket(slot->packet)->Wire) : NULL;
    leave(&slot->busy);
    return value;
}

xvalue* xl6XmqttSessionSlotCopyPrefix(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return NULL;
    xvalue* value = hasFrame(slot) ? xrtValueBytes(slot->frame.Prefix) : NULL;
    leave(&slot->busy);
    return value;
}

xvalue* xl6XmqttSessionSlotCopyTail(XL6XmqttSessionSlot* slot)
{
    if (!enter(&slot->busy)) return NULL;
    xvalue* value = hasFrame(slot) ? xrtValueBytes(slot->frame.Tail) : NULL;
    leave(&slot->busy);
    return value;
}

int xl6XmqttSessionSlotWriteFrame(XL6XmqttSessionSlot* slot, void* output, size_t capacity, size_t* written)
{
    if (!enter(&slot->busy)) return 0;
    bool ok = hasFrame(slot);
    if (ok) {
        const xmqttsessionframe* frame = &slot->frame;
        size_t bytes = frame->Prefix.Size + frame->Tail.Size;
        if (capacity < bytes || !output) ok = sessionError(XERR_RANGE, "MQTT frame buffer is too small");
        else {
            memcpy(output, frame->Prefix.Data, frame->Prefix.Size);
            if (frame->Tail.Size) memcpy((uint8*)output + frame->Prefix.Size, frame->Tail.Data, frame->Tail.Size);
            *written = bytes;
        }
    }
    leave(&slot->busy);
    return ok;
}
