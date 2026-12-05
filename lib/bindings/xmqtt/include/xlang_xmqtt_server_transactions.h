#ifndef XLANG_XMQTT_SERVER_TRANSACTIONS_H
#define XLANG_XMQTT_SERVER_TRANSACTIONS_H

#include "xlang_xmqtt_server.h"

typedef struct XL6XmqttServerSessionRequest XL6XmqttServerSessionRequest;
typedef struct XL6XmqttServerSessionTicket XL6XmqttServerSessionTicket;
typedef void (*XL6XmqttServerSessionSubmit)(XL6XmqttServerSessionRequest*, void*);

typedef struct XL6XmqttServerSessionInfo {
    xmqttserversessionoperation Operation;
    uint16 Identifier;
    bool HasTransaction;
} XL6XmqttServerSessionInfo;

typedef struct XL6XmqttServerTransactionInfo {
    xmqttserversessionkey Key, DeliveryKey;
    xmqttversion Version;
    uint32 ExpiryInterval;
    uint8 Reason;
    uint32 OutgoingExpiry;
    uint8 OutgoingPhase;
    uint64 OfflineLifetimeMs;
    double ClosedAt;
    bool EndSession, HasRetained;
    uint32 WillDelay;
    XL6XmqttServerRetainedInfo Retained;
} XL6XmqttServerTransactionInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttServerSessionTicketPolicy;
int xl6XmqttServerSessionRequestTake(XL6XmqttServerSessionRequest*, XL6XmqttServerSessionTicket**);
void xl6XmqttServerSessionTicketRollback(XL6XmqttServerSessionTicket*);

int xl6XmqttServerSessionRequestInfo(XL6XmqttServerSessionRequest*, XL6XmqttServerSessionInfo*);
int xl6XmqttServerSessionTicketInfo(XL6XmqttServerSessionTicket*, XL6XmqttServerSessionInfo*);
int xl6XmqttServerSessionRequestTransactionInfo(XL6XmqttServerSessionRequest*, XL6XmqttServerTransactionInfo*);
int xl6XmqttServerSessionTicketTransactionInfo(XL6XmqttServerSessionTicket*, XL6XmqttServerTransactionInfo*);
xbytesview xl6XmqttServerSessionRequestClientId(XL6XmqttServerSessionRequest*);
xbytesview xl6XmqttServerSessionRequestWill(XL6XmqttServerSessionRequest*);
xbytesview xl6XmqttServerSessionRequestRetainedTopic(XL6XmqttServerSessionRequest*);
xbytesview xl6XmqttServerSessionRequestRetainedPublisher(XL6XmqttServerSessionRequest*);
xbytesview xl6XmqttServerSessionRequestRetainedPublish(XL6XmqttServerSessionRequest*);
xvalue* xl6XmqttServerSessionTicketClientId(XL6XmqttServerSessionTicket*);
xvalue* xl6XmqttServerSessionTicketWill(XL6XmqttServerSessionTicket*);
xvalue* xl6XmqttServerSessionTicketRetainedTopic(XL6XmqttServerSessionTicket*);
xvalue* xl6XmqttServerSessionTicketRetainedPublisher(XL6XmqttServerSessionTicket*);
xvalue* xl6XmqttServerSessionTicketRetainedPublish(XL6XmqttServerSessionTicket*);
bool xl6XmqttServerSessionRequestComplete(XL6XmqttServerSessionRequest*, xmqttserversessionresult);
bool xl6XmqttServerSessionTicketComplete(XL6XmqttServerSessionTicket*, xmqttserversessionresult);

int xl6XmqttServerSessionRequestSubscriptions(XL6XmqttServerSessionRequest*, xmqttserversessionvisitor, void*, bool*);
int xl6XmqttServerSessionTicketSubscriptions(XL6XmqttServerSessionTicket*, xmqttserversessionvisitor, void*, bool*);
int xl6XmqttServerSessionRequestRecipients(XL6XmqttServerSessionRequest*, xmqttservertransactionvisitor, void*, bool*);
int xl6XmqttServerSessionTicketRecipients(XL6XmqttServerSessionTicket*, xmqttservertransactionvisitor, void*, bool*);
xbytesview xl6XmqttServerRecipientClientId(const xmqttservertransactionrecipient*);
xbytesview xl6XmqttServerRecipientPublish(const xmqttservertransactionrecipient*);

bool xl6XmqttServerSetSessionReset(XL6XmqttServer*, XL6XmqttServerSessionSubmit, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttServerSetSessionCommit(XL6XmqttServer*, XL6XmqttServerSessionSubmit, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttServerSetSessionTransactions(XL6XmqttServer*, XL6XmqttServerSessionSubmit, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttServerEnableOutboundTransactions(XL6XmqttServer*);
bool xl6XmqttServerEnableQos1Transactions(XL6XmqttServer*);
bool xl6XmqttServerEnableSubscriptionTransactions(XL6XmqttServer*);
bool xl6XmqttServerEnableSessionExpiryTransactions(XL6XmqttServer*);
bool xl6XmqttServerEnableWillTransactions(XL6XmqttServer*);
bool xl6XmqttServerEnableRetainedTransactions(XL6XmqttServer*);

#endif
