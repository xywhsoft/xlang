#ifndef XLANG_XMQTT_NEGOTIATION_H
#define XLANG_XMQTT_NEGOTIATION_H

#include "xlang_xmqtt_packet.h"

typedef struct XL6XmqttNegotiated XL6XmqttNegotiated;

typedef struct XL6XmqttNegotiationReport {
    xmqttnegotiationstatus Status;
    bool HasIssue;
    xmqttnegotiationissue Issue;
    size_t Required;
    int ErrorKind;
    int32 ErrorCode;
} XL6XmqttNegotiationReport;

typedef struct XL6XmqttNegotiatedInfo {
    size_t Size;
    xmqttversion Version;
    bool Accepted, SessionPresent, ServerAssignedId, HasAuthMethod;
    uint8 Reason, MaximumQos;
    bool RetainAvailable, WildcardAvailable, SharedAvailable, SubscriptionIdsAvailable;
    uint16 KeepAlive, SendReceiveMaximum, ReceiveMaximum, SendAliasMaximum, ReceiveAliasMaximum;
    uint32 SendPacketBytes, ReceivePacketBytes, RequestedSessionExpiry, SessionExpiry;
    size_t ClientIdBytes, AuthMethodBytes, ServerReferenceBytes, ResponseInfoBytes;
    bool HasServerReference, HasResponseInfo;
} XL6XmqttNegotiatedInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttNegotiatedPolicy;

static inline int xl6XmqttNegotiationDefaults(xmqttnegotiationconfig* config)
{
    return xmqttNegotiationConfigInit(config);
}

int xl6XmqttNegotiatedOpen(XL6XmqttNegotiated** output);
void xl6XmqttNegotiatedRollback(XL6XmqttNegotiated* value);
bool xl6XmqttNegotiatedClear(XL6XmqttNegotiated* value);
void xl6XmqttNegotiate(XL6XmqttNegotiated* value, XL6XmqttPacket* connect, XL6XmqttPacket* connack,
    const xmqttnegotiationconfig* config, XL6XmqttProperties* connectProperties, XL6XmqttProperties* ackProperties,
    XL6XmqttProperties* will, XL6XmqttNegotiationReport* report);
void xl6XmqttNegotiatedCheck(XL6XmqttNegotiated* value, XL6XmqttPacket* packet, const xmqttcodecconfig* codec,
    XL6XmqttProperties* properties, XL6XmqttProperties* will, XL6XmqttNegotiationReport* report);
bool xl6XmqttNegotiatedRaiseError(XL6XmqttNegotiated* value);
int xl6XmqttNegotiatedInfo(const XL6XmqttNegotiated* value, XL6XmqttNegotiatedInfo* output);
void xl6XmqttProjectNegotiatedInfo(const xmqttnegotiated* peer, XL6XmqttNegotiatedInfo* output);
xbytesview xl6XmqttNegotiatedCopyClientId(const XL6XmqttNegotiated* value);
xbytesview xl6XmqttNegotiatedCopyAuthMethod(const XL6XmqttNegotiated* value);
xbytesview xl6XmqttNegotiatedCopyServerReference(const XL6XmqttNegotiated* value);
xbytesview xl6XmqttNegotiatedCopyResponseInfo(const XL6XmqttNegotiated* value);

typedef struct XL6XmqttPropertyLoans {
    struct {
        XL6XmqttProperties* table;
        xmqttpropertylist rows;
    } entries[3];
    size_t count;
} XL6XmqttPropertyLoans;

const xmqttpacket* xl6XmqttWithProperties(const xmqttpacket* descriptor, XL6XmqttProperties* properties,
    XL6XmqttProperties* will, XL6XmqttPropertyLoans* loans, xmqttpacket* prepared);
void xl6XmqttEndPropertyLoans(XL6XmqttPropertyLoans* loans);

typedef struct XL6XmqttNegotiationCapture {
    XL6XmqttNegotiated* target;
    /* CONNECT identity plus the four possible property views. */
    xvalue* held[5];
    xrtownershipscope mutation;
} XL6XmqttNegotiationCapture;

bool xl6XmqttPrepareCapture(XL6XmqttNegotiationCapture* capture, XL6XmqttNegotiated* target,
    const XL6XmqttPacketLoan* connect, const XL6XmqttPacketLoan* ack,
    const XL6XmqttProperties* connectProperties, const XL6XmqttProperties* ackProperties);
void xl6XmqttFinishCapture(XL6XmqttNegotiationCapture* capture, xmqttnegotiated* peer,
    const XL6XmqttPacketLoan* connect, const XL6XmqttPacketLoan* ack,
    const XL6XmqttProperties* connectProperties, const XL6XmqttProperties* ackProperties);

#endif
