#include "xlang_xmqtt_client.h"
#include "xmqtt_worker_internal.h"

static bool dropMessage(void* raw) { xmqttMessageRelease(raw); return true; }
static bool dropReady(void* raw) { xl6XmqttReadyDrop(raw); return true; }
static bool dropAuthTicket(void* raw) { xmqttAuthRelease(raw); return true; }

const XL6_ForeignViewDescriptorV1 xl6XmqttMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.client_message", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropMessage, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

const XL6_ForeignViewDescriptorV1 xl6XmqttReadyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.client_ready", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropReady
};

const XL6_ForeignViewDescriptorV1 xl6XmqttAuthTicketPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.auth_ticket", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropAuthTicket, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool traceResult(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    (void)visit;
    (void)context;
    const XL6XmqttClientResult* result = raw;
    return !result->future && !result->admissionError;
}

static bool dropResult(void* raw)
{
    xl6XmqttCommitClear(raw);
    xl6XmqttCommitRollback(raw);
    return true;
}

#define RESULT_POLICY(Name, Family) \
    const XL6_ForeignViewDescriptorV1 xl6Xmqtt##Name##Policy = { \
        .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG, \
        .family = Family, .watchAlignment = 1, .callBytes = sizeof(XL6XmqttCallScope), \
        .callAlignment = _Alignof(XL6XmqttCallScope), .Destroy = dropResult, .TraceRaw = traceResult, \
        .CallBegin = xl6XmqttCallScopeBegin, .CallEnd = xl6XmqttCallScopeEnd, \
        .Busy = xl6XmqttCallScopeBusy, .RequestClose = xl6XmqttCallScopeAllowsClose, \
        .flags = XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE \
    };
RESULT_POLICY(Write, "xmqtt.client_write")
RESULT_POLICY(Subscription, "xmqtt.client_subscription")
RESULT_POLICY(AuthResult, "xmqtt.client_auth_result")

static bool pending(xfuture* future)
{
    return !future || xrtFutureState(future) == XFUTURE_PENDING;
}

static const xmqttreadyresult* readyResult(xfuture* future)
{
    XL6XmqttCommit result = {.future = future};
    return xl6XmqttCommitResolved(&result);
}

static bool raiseCause(const xerror* cause)
{
    if (!cause) return true;
    xrtSetErrorTake(xrtErrorRef(cause));
    return false;
}

int xl6XmqttReadyPoll(xfuture* future, XL6XmqttReadyInfo* output)
{
    if (pending(future)) return 0;
    const xmqttreadyresult* value = readyResult(future);
    if (!value) return -1;
    *output = (XL6XmqttReadyInfo){.Status = value->Status, .Reason = value->Reason,
        .HasConnack = value->Connack != NULL, .HasCause = value->Cause != NULL};
    xl6XmqttProjectNegotiatedInfo(&value->Negotiated, &output->Negotiated);
    return 1;
}

bool xl6XmqttReadyRaiseCause(xfuture* future)
{
    const xmqttreadyresult* value = readyResult(future);
    return value && raiseCause(value->Cause);
}

int xl6XmqttMessageRetain(const xmqttmessage* value, const xmqttmessage** output)
{
    if (value && !xmqttMessageRetain(value)) return -1;
    *output = value;
    return 0;
}

int xl6XmqttAuthTicketMessage(const xmqttauthticket* ticket, const xmqttmessage** output)
{
    return xl6XmqttMessageRetain(xmqttAuthMessage(ticket), output);
}

xmqttclientadmission xl6XmqttAuthRespond(xmqttauthticket* ticket, XL6XmqttPacket* packet, XL6XmqttProperties* properties)
{
    XL6XmqttPacketLoan loan;
    if (!xl6XmqttPacketBorrowDescriptor(packet, &loan)) return XMQTT_ADMISSION_ERROR;
    XL6XmqttPropertyLoans propertyLoans = {0};
    xmqttpacket prepared;
    const xmqttpacket* response = xl6XmqttWithProperties(loan.descriptor, properties, NULL, &propertyLoans, &prepared);
    xmqttclientadmission status = response ? xmqttAuthRespond(ticket, response) : XMQTT_ADMISSION_ERROR;
    xl6XmqttEndPropertyLoans(&propertyLoans);
    xl6XmqttPacketEndDescriptor(packet);
    return status;
}

int xl6XmqttReadyConnack(xfuture* future, const xmqttmessage** output)
{
    const xmqttreadyresult* value = readyResult(future);
    return value ? xl6XmqttMessageRetain(value->Connack, output) : -1;
}

#define READY_TEXT(Field) \
    xbytesview xl6XmqttReady##Field(xfuture* future) \
    { \
        const xmqttreadyresult* value = readyResult(future); \
        if (!value) return (xbytesview){0}; \
        return (xbytesview){(cbytes)value->Negotiated.Field.Data, value->Negotiated.Field.Size}; \
    }
READY_TEXT(ClientId)
READY_TEXT(AuthMethod)
READY_TEXT(ServerReference)
READY_TEXT(ResponseInfo)

int xl6XmqttClientResultAllocate(XL6XmqttClientResult** output) { return xl6XmqttCommitAllocate(output); }
void xl6XmqttClientResultRollback(XL6XmqttClientResult* result) { xl6XmqttCommitRollback(result); }
bool xl6XmqttClientResultClear(XL6XmqttClientResult* result) { return xl6XmqttCommitClear(result); }
bool xl6XmqttClientResultRetainInto(XL6XmqttClientResult* result, XL6XmqttClientResult* output)
{ return xl6XmqttCommitRetainInto(result, output); }
bool xl6XmqttClientResultCancel(XL6XmqttClientResult* result) { return xl6XmqttCommitCancel(result); }
xwaitresult xl6XmqttClientResultWaitFor(XL6XmqttClientResult* result, int64 timeout)
{ return xl6XmqttCommitWaitFor(result, timeout); }
bool xl6XmqttClientResultRaiseAdmissionError(XL6XmqttClientResult* result)
{ return xl6XmqttCommitRaiseAdmissionError(result); }

int xl6XmqttWritePoll(XL6XmqttClientResult* result, XL6XmqttWriteInfo* output)
{
    if (pending(result->future)) return 0;
    const xmqttwriteresult* value = xl6XmqttCommitResolved(result);
    if (!value) return -1;
    *output = (XL6XmqttWriteInfo){value->Status, value->Delivery, value->AcceptedBytes, value->Identifier, value->Reason,
        value->PubrecReason, value->PubrecReceived, value->PubcompReceived,
        value->Puback != NULL, value->Pubrec != NULL, value->Pubcomp != NULL, value->Cause != NULL};
    return 1;
}

bool xl6XmqttWriteRaiseCause(XL6XmqttClientResult* result)
{
    const xmqttwriteresult* value = xl6XmqttCommitResolved(result);
    return value && raiseCause(value->Cause);
}

int xl6XmqttWriteStoreOutcome(XL6XmqttClientResult* result, xmqttclientstoreoutcome* output)
{
    if (pending(result->future)) return 0;
    const xmqttwriteresult* value = xl6XmqttCommitResolved(result);
    return value ? xmqttClientStoreOutcome(value, output) : -1;
}

#define WRITE_MESSAGE(Field) \
    int xl6XmqttWrite##Field(XL6XmqttClientResult* result, const xmqttmessage** output) \
    { \
        const xmqttwriteresult* value = xl6XmqttCommitResolved(result); \
        return value ? xl6XmqttMessageRetain(value->Field, output) : -1; \
    }
WRITE_MESSAGE(Puback)
WRITE_MESSAGE(Pubrec)
WRITE_MESSAGE(Pubcomp)

int xl6XmqttSubscriptionOutcomeInfo(const xmqttsubscriptionresult* value, XL6XmqttSubscriptionInfo* output)
{
    *output = (XL6XmqttSubscriptionInfo){value->Status, value->AcceptedBytes, value->Identifier,
        value->Acknowledged, value->Ack != NULL, value->Cause != NULL, value->Requested, value->Granted, value->Rejected};
    return 1;
}

int xl6XmqttSubscriptionPoll(XL6XmqttClientResult* result, XL6XmqttSubscriptionInfo* output)
{
    if (pending(result->future)) return 0;
    const xmqttsubscriptionresult* value = xl6XmqttCommitResolved(result);
    return value ? xl6XmqttSubscriptionOutcomeInfo(value, output) : -1;
}

bool xl6XmqttSubscriptionOutcomeRaiseCause(const xmqttsubscriptionresult* value)
{
    return raiseCause(value->Cause);
}

bool xl6XmqttSubscriptionRaiseCause(XL6XmqttClientResult* result)
{
    const xmqttsubscriptionresult* value = xl6XmqttCommitResolved(result);
    return value && xl6XmqttSubscriptionOutcomeRaiseCause(value);
}

int xl6XmqttSubscriptionOutcomeAck(const xmqttsubscriptionresult* value, const xmqttmessage** output)
{
    return xl6XmqttMessageRetain(value->Ack, output);
}

int xl6XmqttSubscriptionAck(XL6XmqttClientResult* result, const xmqttmessage** output)
{
    const xmqttsubscriptionresult* value = xl6XmqttCommitResolved(result);
    return value ? xl6XmqttSubscriptionOutcomeAck(value, output) : -1;
}

int xl6XmqttAuthResultPoll(XL6XmqttClientResult* result, XL6XmqttAuthInfo* output)
{
    if (pending(result->future)) return 0;
    const xmqttauthresult* value = xl6XmqttCommitResolved(result);
    if (!value) return -1;
    *output = (XL6XmqttAuthInfo){value->Status, value->AcceptedBytes, value->Final != NULL, value->Cause != NULL};
    return 1;
}

bool xl6XmqttAuthResultRaiseCause(XL6XmqttClientResult* result)
{
    const xmqttauthresult* value = xl6XmqttCommitResolved(result);
    return value && raiseCause(value->Cause);
}

int xl6XmqttAuthResultFinal(XL6XmqttClientResult* result, const xmqttmessage** output)
{
    const xmqttauthresult* value = xl6XmqttCommitResolved(result);
    return value ? xl6XmqttMessageRetain(value->Final, output) : -1;
}

int xl6XmqttMessageInfo(const xmqttmessage* value, XL6XmqttPacketInfo* output)
{
    const xmqttpacket* packet = xmqttMessagePacket(value);
    *output = (XL6XmqttPacketInfo){packet->Type, packet->Flags, packet->Identifier, packet->Reason,
        packet->SessionPresent, packet->Properties.Count, {0, packet->Wire.Size}};
    return 1;
}

static const xmqttproperty* propertyAt(const xmqttpacket* packet, size_t index)
{
    if (index < packet->Properties.Count) return &packet->Properties.Data[index];
    xrtSetErrorKind(XERR_RANGE);
    return NULL;
}

int xl6XmqttMessageProperty(const xmqttmessage* value, size_t index, XL6XmqttProperty* output)
{
    const xmqttpacket* packet = xmqttMessagePacket(value);
    const xmqttproperty* property = propertyAt(packet, index);
    if (!property) return 0;
    xl6XmqttProjectProperty(property, packet->Wire, output);
    return 1;
}

xbytesview xl6XmqttMessagePropertyFirst(const xmqttmessage* value, size_t index)
{
    const xmqttproperty* property = propertyAt(xmqttMessagePacket(value), index);
    return property ? xl6XmqttPropertyField(property, false) : (xbytesview){0};
}

xbytesview xl6XmqttMessagePropertySecond(const xmqttmessage* value, size_t index)
{
    const xmqttproperty* property = propertyAt(xmqttMessagePacket(value), index);
    return property ? xl6XmqttPropertyField(property, true) : (xbytesview){0};
}

xbytesview xl6XmqttMessageWire(const xmqttmessage* value) { return xmqttMessagePacket(value)->Wire; }

xbytesview xl6XmqttMessageTopic(const xmqttmessage* value)
{
    const xmqttpacket* packet = xmqttMessagePacket(value);
    if (packet->Type != XMQTT_PACKET_PUBLISH) return (xbytesview){0};
    return (xbytesview){(cbytes)packet->Body.Publish.Topic.Data, packet->Body.Publish.Topic.Size};
}

xbytesview xl6XmqttMessagePayload(const xmqttmessage* value)
{
    const xmqttpacket* packet = xmqttMessagePacket(value);
    return packet->Type == XMQTT_PACKET_PUBLISH ? packet->Body.Publish.Payload : (xbytesview){0};
}

xbytesview xl6XmqttMessageReasons(const xmqttmessage* value)
{
    const xmqttpacket* packet = xmqttMessagePacket(value);
    return packet->Type == XMQTT_PACKET_SUBACK || packet->Type == XMQTT_PACKET_UNSUBACK ?
        packet->Body.Reasons : (xbytesview){0};
}
