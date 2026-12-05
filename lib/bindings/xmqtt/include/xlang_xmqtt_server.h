#ifndef XLANG_XMQTT_SERVER_H
#define XLANG_XMQTT_SERVER_H

#include "xlang_xmqtt_client.h"

typedef struct XL6XmqttServer XL6XmqttServer;
typedef struct XL6XmqttServerConnect XL6XmqttServerConnect;
typedef struct XL6XmqttServerTopic XL6XmqttServerTopic;
typedef struct XL6XmqttServerAuthRequest XL6XmqttServerAuthRequest;
typedef struct XL6XmqttServerAuthExchange XL6XmqttServerAuthExchange;
typedef struct XL6XmqttServerRetainedRequest XL6XmqttServerRetainedRequest;
typedef struct XL6XmqttServerRetainedTicket XL6XmqttServerRetainedTicket;
typedef struct XL6XmqttServerRetainedInfo {
    xmqttversion Version;
    uint64 RemainingMilliseconds;
    double Received;
    bool Remove;
} XL6XmqttServerRetainedInfo;
typedef void (*XL6XmqttServerRetainedSubmit)(XL6XmqttServerRetainedRequest*, void*);
typedef xmqttserverauthdecision (*XL6XmqttServerAuthStep)(XL6XmqttServerAuthRequest*, void*);
typedef void (*XL6XmqttServerAuthRelease)(XL6XmqttServerAuthExchange*, void*);

typedef struct XL6XmqttServerAuthConfig {
    size_t Size, MaxRounds, MaxExchangeBytes;
    int64 ReauthTimeout;
} XL6XmqttServerAuthConfig;
typedef xmqttserverpermission (*XL6XmqttServerAuthorize)(xmqttversion, XL6XmqttServerConnect*, void*);
typedef xmqttserverpermission (*XL6XmqttServerAuthorizeTopic)(xmqttversion, XL6XmqttServerTopic*, void*);

typedef struct XL6XmqttServerConfig {
    size_t Size, MaxConnections, MaxClientIdBytes, MaxPersistentSessions;
    size_t MaxSubscriptions, MaxSubscriptionsPerConnection, MaxSubscribersPerTopic, MaxTopicBytes;
    size_t MaxWildcardNodes, MaxRetainedTopics, MaxRetainedBytes;
    size_t MaxOutgoingPublishes, MaxOutgoingPublishesPerConnection, MaxOutgoingPublishBytes, MaxIncomingPublishes;
    uint16 ReceiveMaximum;
    int64 ConnectTimeout;
    xmqttcodecconfig Codec;
    bool Allow311;
    size_t MaxWillBytes;
} XL6XmqttServerConfig;

typedef struct XL6XmqttServerListenConfig {
    xnetstreamconfig Stream;
    uint64 Affinity;
    uint32 AcceptConcurrency, AcceptQueueLimit;
    int Backlog;
    xnetacceptdistribution Distribution;
    bool ReuseAddress, ReusePort, ExclusiveAddress, IPv6Only;
} XL6XmqttServerListenConfig;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttServerPolicy;
int xl6XmqttServerDefaults(XL6XmqttServerConfig*);
int xl6XmqttServerAuthDefaults(XL6XmqttServerAuthConfig*);
int xl6XmqttServerListenDefaults(XL6XmqttServerListenConfig*);
int xl6XmqttServerAllocate(XL6XmqttServer**);
void xl6XmqttServerRollback(XL6XmqttServer*);
bool xl6XmqttServerStart(XL6XmqttServer*, xvalue*, const XL6XmqttServerConfig*,
    XL6XmqttServerAuthorize, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthorizeTopic, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttServerStartAuth(XL6XmqttServer*, xvalue*, const XL6XmqttServerConfig*, const XL6XmqttServerAuthConfig*,
    XL6XmqttServerAuthStep, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthRelease, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthorize, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthorizeTopic, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttServerStartAuthRequired(XL6XmqttServer*, xvalue*, const XL6XmqttServerConfig*, const XL6XmqttServerAuthConfig*,
    XL6XmqttServerAuthStep, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthRelease, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthorize, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttServerAuthorizeTopic, void*, const XL6XmqttClientCallbackOwner*);
int xl6XmqttServerListenTcp(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, uint16*);
int xl6XmqttServerListenTls(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, uint16*);
int xl6XmqttServerListenTlsWithOptions(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, xvalue*, uint16*);
int xl6XmqttServerListenWs(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xstrview, int64, uint32, uint16*);
int xl6XmqttServerListenWss(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, xstrview, int64, uint32, uint16*);
int xl6XmqttServerListenWssWithOptions(XL6XmqttServer*, xvalue*, const XL6XmqttServerListenConfig*, xvalue*, xvalue*, xstrview, int64, uint32, uint16*);
int xl6XmqttServerInfo(XL6XmqttServer*, xmqttserverinfo*);
bool xl6XmqttServerStop(XL6XmqttServer*);
bool xl6XmqttServerCloseForCheckpoint(XL6XmqttServer*);
bool xl6XmqttServerSetRetainedCommit(XL6XmqttServer*, size_t, XL6XmqttServerRetainedSubmit, void*,
    const XL6XmqttClientCallbackOwner*);
int xl6XmqttServerRetainedRequestInfo(XL6XmqttServerRetainedRequest*, XL6XmqttServerRetainedInfo*);
xbytesview xl6XmqttServerRetainedRequestTopic(XL6XmqttServerRetainedRequest*);
xbytesview xl6XmqttServerRetainedRequestPublisher(XL6XmqttServerRetainedRequest*);
xbytesview xl6XmqttServerRetainedRequestPublish(XL6XmqttServerRetainedRequest*);
bool xl6XmqttServerRetainedRequestComplete(XL6XmqttServerRetainedRequest*, xmqttserverretainedresult);
int xl6XmqttServerRetainedRequestTake(XL6XmqttServerRetainedRequest*, XL6XmqttServerRetainedTicket**);
extern const XL6_ForeignViewDescriptorV1 xl6XmqttServerRetainedTicketPolicy;
void xl6XmqttServerRetainedTicketRollback(XL6XmqttServerRetainedTicket*);
int xl6XmqttServerRetainedTicketInfo(XL6XmqttServerRetainedTicket*, XL6XmqttServerRetainedInfo*);
xvalue* xl6XmqttServerRetainedTicketTopic(XL6XmqttServerRetainedTicket*);
xvalue* xl6XmqttServerRetainedTicketPublisher(XL6XmqttServerRetainedTicket*);
xvalue* xl6XmqttServerRetainedTicketPublish(XL6XmqttServerRetainedTicket*);
bool xl6XmqttServerRetainedTicketComplete(XL6XmqttServerRetainedTicket*, xmqttserverretainedresult);
int xl6XmqttServerVisitRetained(XL6XmqttServer*, xmqttserverretainedvisitor, void*, bool*);
int xl6XmqttServerVisitSessions(XL6XmqttServer*, xmqttserversessionvisitor, void*, bool*);
bool xl6XmqttServerRestoreRetained(XL6XmqttServer*, const xmqttserverretainedrecord*, size_t, uint64);
bool xl6XmqttServerRestoreSessions(XL6XmqttServer*, const xmqttserversessionrecord*, size_t, uint64);
xbytesview xl6XmqttServerRetainedPublisher(const xmqttserverretainedrecord*);
xbytesview xl6XmqttServerRetainedPublish(const xmqttserverretainedrecord*);
xbytesview xl6XmqttServerSessionData(const xmqttserversessionrecord*);
xbytesview xl6XmqttServerSessionGroup(const xmqttserversessionrecord*);
xwaitresult xl6XmqttServerWaitFor(XL6XmqttServer*, int64);

int xl6XmqttServerConnectFields(const XL6XmqttServerConnect*, XL6XmqttConnectOptions*);
xbytesview xl6XmqttServerConnectClientId(const XL6XmqttServerConnect*);
xbytesview xl6XmqttServerConnectUsername(const XL6XmqttServerConnect*);
xbytesview xl6XmqttServerConnectPassword(const XL6XmqttServerConnect*);
xbytesview xl6XmqttServerConnectWillTopic(const XL6XmqttServerConnect*);
xbytesview xl6XmqttServerConnectWillPayload(const XL6XmqttServerConnect*);
size_t xl6XmqttServerConnectWillPropertyCount(const XL6XmqttServerConnect*);
int xl6XmqttServerConnectWillProperty(const XL6XmqttServerConnect*, size_t, XL6XmqttProperty*);
xbytesview xl6XmqttServerConnectWillPropertyFirst(const XL6XmqttServerConnect*, size_t);
xbytesview xl6XmqttServerConnectWillPropertySecond(const XL6XmqttServerConnect*, size_t);
int xl6XmqttServerConnectInfo(const XL6XmqttServerConnect*, xmqttserverinfo*);
bool xl6XmqttServerConnectStop(const XL6XmqttServerConnect*);
xbytesview xl6XmqttServerTopicClientId(const XL6XmqttServerTopic*);
xbytesview xl6XmqttServerTopicName(const XL6XmqttServerTopic*);
bool xl6XmqttServerTopicPublishing(const XL6XmqttServerTopic*);
int xl6XmqttServerTopicInfo(const XL6XmqttServerTopic*, xmqttserverinfo*);
bool xl6XmqttServerTopicStop(const XL6XmqttServerTopic*);
xmqttserverauthphase xl6XmqttServerAuthPhase(const XL6XmqttServerAuthRequest*);
xbytesview xl6XmqttServerAuthClientId(const XL6XmqttServerAuthRequest*);
xbytesview xl6XmqttServerAuthMethod(const XL6XmqttServerAuthRequest*);
xbytesview xl6XmqttServerAuthData(const XL6XmqttServerAuthRequest*);
XL6XmqttServerConnect* xl6XmqttServerAuthConnect(XL6XmqttServerAuthRequest*);
int xl6XmqttServerAuthGetExchange(const XL6XmqttServerAuthRequest*, xvalue**);
bool xl6XmqttServerAuthSetExchange(XL6XmqttServerAuthRequest*, xvalue*);
bool xl6XmqttServerAuthSetReply(XL6XmqttServerAuthRequest*, xvalue*);
bool xl6XmqttServerAuthOmitReply(XL6XmqttServerAuthRequest*);
int xl6XmqttServerAuthExchangeValue(const XL6XmqttServerAuthExchange*, xvalue**);
#endif
