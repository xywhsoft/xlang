#include "xlang_xmqtt_negotiation.h"

enum { CLIENT_ID, AUTH_METHOD, SERVER_REFERENCE, RESPONSE_INFO, TEXT_FIELDS };

struct XL6XmqttNegotiated {
    xmqttnegotiated peer;
    xvalue* owners[TEXT_FIELDS];
    xerror* error;
    bool failed;
    bool active;
};

static bool fail(xerrkind kind, cstr message)
{
    xrtSetErrorInfo(kind, "xrt.mqtt", XMQTT_NEGOTIATION_ARGUMENT, message);
    return false;
}

static bool allowClose(void* raw)
{
    const XL6XmqttNegotiated* value = raw;
    return !value->active || fail(XERR_STATE, "MQTT negotiation operation is active");
}

static bool begin(XL6XmqttNegotiated* value)
{
    if (!allowClose(value)) return false;
    value->active = true;
    return true;
}

static void releaseOwners(xvalue** owners)
{
    for (size_t i = 0; i < TEXT_FIELDS; ++i) {
        xrtValueRelease(owners[i]);
        owners[i] = NULL;
    }
}

static bool clear(XL6XmqttNegotiated* value)
{
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) return false;
    value->peer = (xmqttnegotiated){0};
    releaseOwners(value->owners);
    bool ok = xrtOwnershipScopeEnd(&mutation);
    xrtErrorFree(value->error);
    value->error = NULL;
    value->failed = false;
    return ok;
}

static bool trace(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6XmqttNegotiated* value = raw;
    for (size_t i = 0; i < TEXT_FIELDS; ++i)
        if (value->owners[i] && !visit(xrtValueOwnership(value->owners[i]), user)) return false;
    return true;
}

void xl6XmqttNegotiatedRollback(XL6XmqttNegotiated* value)
{
    xrtFree(value);
}

static bool destroy(void* raw)
{
    XL6XmqttNegotiated* value = raw;
    if (!begin(value)) return false;
    if (!clear(value)) {
        value->active = false;
        return false;
    }
    xl6XmqttNegotiatedRollback(value);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XmqttNegotiatedPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xmqtt.negotiated", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroy, .TraceRaw = trace, .RequestClose = allowClose,
    .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE | XL6_FOREIGN_VIEW_CONTINUABLE_FINALIZE
};

int xl6XmqttNegotiatedOpen(XL6XmqttNegotiated** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

bool xl6XmqttNegotiatedClear(XL6XmqttNegotiated* value)
{
    if (!begin(value)) return false;
    bool ok = clear(value);
    value->active = false;
    return ok;
}

static bool loanProperties(XL6XmqttPropertyLoans* loans, XL6XmqttProperties* table, xmqttpropertylist* rows)
{
    if (!table) return true;
    for (size_t i = 0; i < loans->count; ++i) {
        if (loans->entries[i].table == table) {
            *rows = loans->entries[i].rows;
            return true;
        }
    }
    if (!xl6XmqttPropertiesBorrow(table, rows)) return false;
    loans->entries[loans->count].table = table;
    loans->entries[loans->count++].rows = *rows;
    return true;
}

void xl6XmqttEndPropertyLoans(XL6XmqttPropertyLoans* loans)
{
    while (loans->count) xl6XmqttPropertiesEndBorrow(loans->entries[--loans->count].table);
}

const xmqttpacket* xl6XmqttWithProperties(const xmqttpacket* descriptor, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, XL6XmqttPropertyLoans* loans, xmqttpacket* prepared)
{
    if (!properties && !will) return descriptor;
    if (will && descriptor->Type != XMQTT_PACKET_CONNECT) {
        fail(XERR_ARGUMENT, "Will properties require an MQTT CONNECT packet");
        return NULL;
    }
    *prepared = *descriptor;
    if (!loanProperties(loans, properties, &prepared->Properties) ||
        (will && !loanProperties(loans, will, &prepared->Body.Connect.WillProperties))) return NULL;
    return prepared;
}

static void textOwners(const xmqttnegotiated* peer, const XL6XmqttPacketLoan* connect, const XL6XmqttPacketLoan* ack,
    const XL6XmqttProperties* connectProperties, const XL6XmqttProperties* ackProperties, xvalue** owners)
{
    if (peer->ClientId.Size && !peer->ServerAssignedId) owners[CLIENT_ID] = connect->clientIdOwner;
    if (peer->AuthMethod.Size) {
        if (connectProperties) {
            const xmqttpropertyid method = XMQTT_PROPERTY_AUTH_METHOD;
            xl6XmqttPropertiesFindTextOwners(connectProperties, &method, &owners[AUTH_METHOD], 1);
        } else {
            owners[AUTH_METHOD] = connect->inputOwner;
        }
    }
    const bool assigned = peer->ClientId.Size && peer->ServerAssignedId;
    if (!assigned && !peer->ServerReference.Size && !peer->ResponseInfo.Size) return;
    if (ackProperties) {
        const xmqttpropertyid ids[] = {
            assigned ? XMQTT_PROPERTY_ASSIGNED_CLIENT_ID : 0,
            peer->ServerReference.Size ? XMQTT_PROPERTY_SERVER_REFERENCE : 0,
            peer->ResponseInfo.Size ? XMQTT_PROPERTY_RESPONSE_INFO : 0,
        };
        xvalue* sources[3];
        xl6XmqttPropertiesFindTextOwners(ackProperties, ids, sources, 3);
        if (assigned) owners[CLIENT_ID] = sources[0];
        owners[SERVER_REFERENCE] = sources[1];
        owners[RESPONSE_INFO] = sources[2];
    } else {
        if (assigned) owners[CLIENT_ID] = ack->inputOwner;
        if (peer->ServerReference.Size) owners[SERVER_REFERENCE] = ack->inputOwner;
        if (peer->ResponseInfo.Size) owners[RESPONSE_INFO] = ack->inputOwner;
    }
}

static void preserveEmpty(xstrview* field, bool present)
{
    if (!field->Size) field->Data = present ? "" : NULL;
}

static void stabilizeText(xmqttnegotiated* peer)
{
    preserveEmpty(&peer->ClientId, peer->Accepted);
    preserveEmpty(&peer->AuthMethod, peer->HasAuthMethod);
    preserveEmpty(&peer->ServerReference, peer->ServerReference.Data != NULL);
    preserveEmpty(&peer->ResponseInfo, peer->ResponseInfo.Data != NULL);
}

bool xl6XmqttPrepareCapture(XL6XmqttNegotiationCapture* capture, XL6XmqttNegotiated* target,
    const XL6XmqttPacketLoan* connect, const XL6XmqttPacketLoan* ack,
    const XL6XmqttProperties* connectProperties, const XL6XmqttProperties* ackProperties)
{
    if (!begin(target)) return false;
    const xmqttpropertyid method = XMQTT_PROPERTY_AUTH_METHOD;
    const xmqttpropertyid ackIds[] = {
        XMQTT_PROPERTY_ASSIGNED_CLIENT_ID, XMQTT_PROPERTY_SERVER_REFERENCE, XMQTT_PROPERTY_RESPONSE_INFO
    };
    xvalue* sources[] = {connect->clientIdOwner, connect->inputOwner, ack->inputOwner, ack->inputOwner, ack->inputOwner};
    if (connectProperties) xl6XmqttPropertiesFindTextOwners(connectProperties, &method, &sources[1], 1);
    if (ackProperties) xl6XmqttPropertiesFindTextOwners(ackProperties, ackIds, &sources[2], 3);
    for (size_t i = 0; i < sizeof(sources) / sizeof(*sources); ++i) {
        if (!sources[i]) continue;
        bool seen = false;
        for (size_t j = 0; j < i; ++j) seen |= capture->held[j] == sources[i];
        if (!seen && !(capture->held[i] = xrtValueRetain(sources[i]))) goto failCapture;
    }
    if (!xrtOwnershipMutationBegin(&capture->mutation)) goto failCapture;
    capture->target = target;
    return true;

failCapture:
    for (size_t i = 0; i < sizeof(capture->held) / sizeof(*capture->held); ++i) xrtValueRelease(capture->held[i]);
    target->active = false;
    return false;
}

void xl6XmqttFinishCapture(XL6XmqttNegotiationCapture* capture, xmqttnegotiated* peer,
    const XL6XmqttPacketLoan* connect, const XL6XmqttPacketLoan* ack,
    const XL6XmqttProperties* connectProperties, const XL6XmqttProperties* ackProperties)
{
    XL6XmqttNegotiated* target = capture->target;
    if (peer) {
        xvalue* sources[TEXT_FIELDS] = {0};
        textOwners(peer, connect, ack, connectProperties, ackProperties, sources);
        stabilizeText(peer);
        releaseOwners(target->owners);
        for (size_t i = 0; i < TEXT_FIELDS; ++i) {
            if (!sources[i]) continue;
            for (size_t j = 0; j < sizeof(capture->held) / sizeof(*capture->held); ++j) {
                if (capture->held[j] != sources[i]) continue;
                target->owners[i] = capture->held[j];
                capture->held[j] = NULL;
                break;
            }
        }
        target->peer = *peer;
        xrtErrorFree(target->error);
        target->error = NULL;
        target->failed = false;
    }
    for (size_t i = 0; i < sizeof(capture->held) / sizeof(*capture->held); ++i) xrtValueRelease(capture->held[i]);
    (void)xrtOwnershipScopeEnd(&capture->mutation);
    target->active = false;
}

static bool publish(XL6XmqttNegotiated* value, xmqttnegotiated* peer, xvalue* const* sources)
{
    const xstrview fields[] = {peer->ClientId, peer->AuthMethod, peer->ServerReference, peer->ResponseInfo};
    xvalue* held[TEXT_FIELDS] = {0};
    for (size_t i = 0; i < TEXT_FIELDS; ++i) {
        if (!fields[i].Size) continue;
        if (!sources[i]) {
            releaseOwners(held);
            return fail(XERR_STATE, "negotiated MQTT text has no source owner");
        }
        bool seen = false;
        for (size_t j = 0; j < i; ++j) seen |= held[j] == sources[i];
        if (!seen && !(held[i] = xrtValueRetain(sources[i]))) {
            releaseOwners(held);
            return false;
        }
    }
    stabilizeText(peer);
    xrtownershipscope mutation = {0};
    if (!xrtOwnershipMutationBegin(&mutation)) {
        releaseOwners(held);
        return false;
    }
    releaseOwners(value->owners);
    for (size_t i = 0; i < TEXT_FIELDS; ++i) value->owners[i] = held[i];
    value->peer = *peer;
    (void)xrtOwnershipScopeEnd(&mutation);
    return true;
}

static void finish(XL6XmqttNegotiated* value, xmqttnegotiationstatus status, xmqttnegotiationissue issue,
    size_t required, xerror* previous, XL6XmqttNegotiationReport* report)
{
    xrtErrorFree(value->error);
    value->error = xrtTakeError();
    value->failed = status < XMQTT_NEGOTIATION_REJECTED;
    *report = (XL6XmqttNegotiationReport){.Status = status, .Required = required};
    if (issue.Status != XMQTT_NEGOTIATION_DONE) {
        report->HasIssue = true;
        report->Issue = issue;
    }
    if (value->error) {
        report->ErrorKind = xrtErrorKind(value->error);
        report->ErrorCode = xrtErrorCode(value->error);
    }
    value->active = false;
    xrtSetErrorTake(previous);
}

void xl6XmqttNegotiate(XL6XmqttNegotiated* value, XL6XmqttPacket* connect, XL6XmqttPacket* connack,
    const xmqttnegotiationconfig* config, XL6XmqttProperties* connectProperties, XL6XmqttProperties* ackProperties,
    XL6XmqttProperties* will, XL6XmqttNegotiationReport* report)
{
    if (!begin(value)) return;
    xerror* previous = xrtTakeError();
    xmqttnegotiationissue issue = {.Status = XMQTT_NEGOTIATION_DONE};
    xmqttnegotiationstatus status = XMQTT_NEGOTIATION_LOCAL_ERROR;
    XL6XmqttPacketLoan first, second;
    XL6XmqttPropertyLoans loans = {0};
    if (xl6XmqttPacketBorrowDescriptor(connect, &first)) {
        if (connect == connack) second = first;
        if (connect == connack || xl6XmqttPacketBorrowDescriptor(connack, &second)) {
            xmqttpacket preparedConnect, preparedAck;
            const xmqttpacket* request = xl6XmqttWithProperties(first.descriptor, connectProperties, will, &loans, &preparedConnect);
            const xmqttpacket* reply = request ? xl6XmqttWithProperties(second.descriptor, ackProperties, NULL, &loans, &preparedAck) : NULL;
            if (reply) {
                xmqttnegotiated peer;
                status = xmqttNegotiate(request, reply, config, &peer, &issue);
                if (status >= XMQTT_NEGOTIATION_REJECTED) {
                    xvalue* sources[TEXT_FIELDS] = {0};
                    textOwners(&peer, &first, &second, connectProperties, ackProperties, sources);
                    if (!publish(value, &peer, sources)) {
                        status = XMQTT_NEGOTIATION_LOCAL_ERROR;
                        issue.Status = XMQTT_NEGOTIATION_DONE;
                    }
                }
            }
            xl6XmqttEndPropertyLoans(&loans);
            if (connect != connack) xl6XmqttPacketEndDescriptor(connack);
        }
        xl6XmqttPacketEndDescriptor(connect);
    }
    finish(value, status, issue, 0, previous, report);
}

void xl6XmqttNegotiatedCheck(XL6XmqttNegotiated* value, XL6XmqttPacket* packet, const xmqttcodecconfig* codec,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, XL6XmqttNegotiationReport* report)
{
    if (!begin(value)) return;
    xerror* previous = xrtTakeError();
    xmqttnegotiationissue issue = {.Status = XMQTT_NEGOTIATION_DONE};
    xmqttnegotiationstatus status = XMQTT_NEGOTIATION_LOCAL_ERROR;
    size_t required = 0;
    XL6XmqttPacketLoan loan;
    if (xl6XmqttPacketBorrowDescriptor(packet, &loan)) {
        XL6XmqttPropertyLoans loans = {0};
        xmqttpacket prepared;
        const xmqttpacket* descriptor = xl6XmqttWithProperties(loan.descriptor, properties, will, &loans, &prepared);
        if (descriptor) status = xmqttNegotiatedPacketCheck(&value->peer, descriptor, codec, &required, &issue);
        xl6XmqttEndPropertyLoans(&loans);
        xl6XmqttPacketEndDescriptor(packet);
    }
    finish(value, status, issue, required, previous, report);
}

bool xl6XmqttNegotiatedRaiseError(XL6XmqttNegotiated* value)
{
    if (!allowClose(value)) return false;
    bool failed = value->failed;
    xerror* error = value->error;
    value->failed = false;
    value->error = NULL;
    if (error) xrtSetErrorTake(error);
    return !failed;
}

static bool hasResult(const XL6XmqttNegotiated* value)
{
    return value->peer.Size != 0 || fail(XERR_STATE, "MQTT negotiation has no committed result");
}

void xl6XmqttProjectNegotiatedInfo(const xmqttnegotiated* peer, XL6XmqttNegotiatedInfo* output)
{
    *output = (XL6XmqttNegotiatedInfo){
        peer->Size, peer->Version, peer->Accepted, peer->SessionPresent, peer->ServerAssignedId, peer->HasAuthMethod,
        peer->Reason, peer->MaximumQos, peer->RetainAvailable, peer->WildcardAvailable, peer->SharedAvailable,
        peer->SubscriptionIdsAvailable, peer->KeepAlive, peer->SendReceiveMaximum, peer->ReceiveMaximum,
        peer->SendAliasMaximum, peer->ReceiveAliasMaximum, peer->SendPacketBytes, peer->ReceivePacketBytes,
        peer->RequestedSessionExpiry, peer->SessionExpiry, peer->ClientId.Size, peer->AuthMethod.Size,
        peer->ServerReference.Size, peer->ResponseInfo.Size, peer->ServerReference.Data != NULL, peer->ResponseInfo.Data != NULL
    };
}

int xl6XmqttNegotiatedInfo(const XL6XmqttNegotiated* value, XL6XmqttNegotiatedInfo* output)
{
    if (!hasResult(value)) return 0;
    xl6XmqttProjectNegotiatedInfo(&value->peer, output);
    return 1;
}

static xbytesview resultBytes(const XL6XmqttNegotiated* value, xstrview field)
{
    return hasResult(value) ? (xbytesview){(cbytes)field.Data, field.Size} : (xbytesview){0};
}

xbytesview xl6XmqttNegotiatedCopyClientId(const XL6XmqttNegotiated* value)
{
    return resultBytes(value, value->peer.ClientId);
}

xbytesview xl6XmqttNegotiatedCopyAuthMethod(const XL6XmqttNegotiated* value)
{
    return resultBytes(value, value->peer.AuthMethod);
}

xbytesview xl6XmqttNegotiatedCopyServerReference(const XL6XmqttNegotiated* value)
{
    return resultBytes(value, value->peer.ServerReference);
}

xbytesview xl6XmqttNegotiatedCopyResponseInfo(const XL6XmqttNegotiated* value)
{
    return resultBytes(value, value->peer.ResponseInfo);
}
