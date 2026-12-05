#ifndef XLANG_XMQTT_RECONNECT_H
#define XLANG_XMQTT_RECONNECT_H

#include "xlang_xmqtt_client.h"
#include "xlang_xmqtt_session.h"

typedef struct XL6XmqttReconnect XL6XmqttReconnect;
typedef struct XL6XmqttReconnectAttempt XL6XmqttReconnectAttempt;
typedef struct XL6XmqttClientLease XL6XmqttClientLease;
typedef void (*XL6XmqttReconnectFactory)(XL6XmqttReconnectAttempt*, void*);

typedef struct XL6XmqttReconnectConfig {
    size_t Size;
    XL6XmqttClientConfig Client;
    size_t MaxControlBytes, MaxLeases, MaxSessionOutgoing, MaxSessionIncoming, MaxSessionBytes, MaxAssignedIdBytes;
    int64 InitialDelay, MaxDelay, StableReset, RecoveryTimeout, RetirementPoll;
    uint32 JitterPermille, MaxAttempts, RetryStatuses;
    uint64 RandomSeed;
    bool CleanStartFirstOnly;
} XL6XmqttReconnectConfig;

typedef struct XL6XmqttSubscriptionsConfig {
    size_t Size, MaxFilters, MaxBytes, MaxBatch;
    int64 OperationTimeout, RetryDelay;
    bool FailOnRejected;
} XL6XmqttSubscriptionsConfig;

typedef struct XL6XmqttInitialSubscription {
    XL6XmqttPacket* Packet;
    XL6XmqttProperties* Properties;
} XL6XmqttInitialSubscription;

extern const XL6_ForeignViewDescriptorV1 xl6XmqttReconnectPolicy, xl6XmqttClientLeasePolicy;

int xl6XmqttReconnectDefaults(XL6XmqttReconnectConfig*);
int xl6XmqttReconnectAllocate(XL6XmqttReconnect**);
void xl6XmqttReconnectRollback(XL6XmqttReconnect*);
bool xl6XmqttReconnectStart(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*, uint64,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, XL6XmqttReconnectFactory, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttProperties*, XL6XmqttProperties*, xmqttreconnectnotify, void*, const XL6XmqttClientCallbackOwner*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttReconnectStartSubscribed(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*, uint64,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, const XL6XmqttSubscriptionsConfig*,
    const XL6XmqttInitialSubscription*, size_t, XL6XmqttReconnectFactory, void*, const XL6XmqttClientCallbackOwner*,
    xmqttsubscriptionsnotify, void*, const XL6XmqttClientCallbackOwner*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttreconnectnotify, void*, const XL6XmqttClientCallbackOwner*, xmqttclientnotify, void*,
    const XL6XmqttClientCallbackOwner*);
bool xl6XmqttReconnectStartStore(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*, uint64,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, XL6XmqttSession*, XL6_ForeignView*, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttReconnectFactory, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttProperties*, XL6XmqttProperties*, xmqttreconnectnotify, void*, const XL6XmqttClientCallbackOwner*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
bool xl6XmqttReconnectStartStoreSubscribed(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*, uint64,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, XL6XmqttSession*, XL6_ForeignView*,
    const XL6XmqttSubscriptionsConfig*, const XL6XmqttInitialSubscription*, size_t, XL6XmqttStoreClock, void*,
    const XL6XmqttClientCallbackOwner*, XL6XmqttReconnectFactory, void*, const XL6XmqttClientCallbackOwner*,
    xmqttsubscriptionsnotify, void*, const XL6XmqttClientCallbackOwner*, XL6XmqttProperties*, XL6XmqttProperties*,
    xmqttreconnectnotify, void*, const XL6XmqttClientCallbackOwner*, xmqttclientnotify, void*,
    const XL6XmqttClientCallbackOwner*);
int xl6XmqttReconnectInfo(XL6XmqttReconnect*, xmqttreconnectinfo*);
int xl6XmqttReconnectEventInfo(xmqttreconnect*, xmqttreconnectinfo*);
bool xl6XmqttReconnectStop(XL6XmqttReconnect*);
xwaitresult xl6XmqttReconnectWaitFor(XL6XmqttReconnect*, int64);

int xl6XmqttSubscriptionsDefaults(XL6XmqttSubscriptionsConfig*);
int xl6XmqttReconnectSubscriptionsInfo(XL6XmqttReconnect*, xmqttsubscriptionsinfo*);
int xl6XmqttReconnectSubscriptionInfo(XL6XmqttReconnect*, xstrview, xmqttsubscriptionintentinfo*);
int xl6XmqttReconnectEventSubscriptionsInfo(xmqttreconnect*, xmqttsubscriptionsinfo*);
int xl6XmqttReconnectEventSubscriptionInfo(xmqttreconnect*, xstrview, xmqttsubscriptionintentinfo*);
int xl6XmqttReconnectSubscribeIntent(XL6XmqttReconnect*, XL6XmqttPacket*, XL6XmqttProperties*, uint64*);
int xl6XmqttReconnectUnsubscribeIntent(XL6XmqttReconnect*, XL6XmqttPacket*, XL6XmqttProperties*, uint64*);
int xl6XmqttReconnectEventSubscribeIntent(xmqttreconnect*, XL6XmqttPacket*, XL6XmqttProperties*, uint64*);
int xl6XmqttReconnectEventUnsubscribeIntent(xmqttreconnect*, XL6XmqttPacket*, XL6XmqttProperties*, uint64*);

xmqttpackettype xl6XmqttSubscriptionRequestType(const xmqttpacket*);
uint16 xl6XmqttSubscriptionRequestIdentifier(const xmqttpacket*);
size_t xl6XmqttSubscriptionRequestCount(const xmqttpacket*);
xbytesview xl6XmqttSubscriptionRequestFilter(const xmqttpacket*, size_t);
int xl6XmqttSubscriptionRequestOptions(const xmqttpacket*, size_t, uint8*);
size_t xl6XmqttSubscriptionRequestPropertyCount(const xmqttpacket*);
int xl6XmqttSubscriptionRequestProperty(const xmqttpacket*, size_t, XL6XmqttProperty*);
xbytesview xl6XmqttSubscriptionRequestPropertyFirst(const xmqttpacket*, size_t);
xbytesview xl6XmqttSubscriptionRequestPropertySecond(const xmqttpacket*, size_t);
int xl6XmqttSubscriptionOutcomeInfo(const xmqttsubscriptionresult*, XL6XmqttSubscriptionInfo*);
bool xl6XmqttSubscriptionOutcomeRaiseCause(const xmqttsubscriptionresult*);
int xl6XmqttSubscriptionOutcomeAck(const xmqttsubscriptionresult*, const xmqttmessage**);

int xl6XmqttReconnectAttemptConfig(XL6XmqttReconnectAttempt*, XL6XmqttClientConfig*);
xbytesview xl6XmqttReconnectAttemptClientId(const XL6XmqttReconnectAttempt*);
bool xl6XmqttReconnectAttemptCleanStart(const XL6XmqttReconnectAttempt*);
bool xl6XmqttReconnectAttemptDurable(const XL6XmqttReconnectAttempt*);
bool xl6XmqttReconnectAttemptReject(XL6XmqttReconnectAttempt*, xmqttclientstatus);
bool xl6XmqttReconnectAttemptConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config);
bool xl6XmqttReconnectAttemptConnectAuth(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const xmqttauthconfig* auth);
bool xl6XmqttReconnectAttemptDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial);
bool xl6XmqttReconnectAttemptDialAuth(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth);
bool xl6XmqttReconnectAttemptDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial);
bool xl6XmqttReconnectAttemptDialAddressesAuth(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const xmqttclientdialconfig* dial, const xmqttauthconfig* auth);
bool xl6XmqttReconnectAttemptTlsConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptTlsConnectAuth(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptTlsDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptTlsDialAuth(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host,
    uint16 port, const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context,
    xstrview serverName, xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptTlsDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptTlsDialAddressesAuth(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttClientTlsOptions* tls, xvalue* context, xstrview serverName,
    xstrview verifyName, const xmqttauthconfig* auth, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptWsConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount);
bool xl6XmqttReconnectAttemptWsDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount);
bool xl6XmqttReconnectAttemptWsDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview authority, xstrview target,
    xstrview origin, const xhttpfield* headers, size_t fieldCount);
bool xl6XmqttReconnectAttemptWsConnectUri(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview origin,
    const xhttpfield* headers, size_t fieldCount);
bool xl6XmqttReconnectAttemptWsConnectUriDirect(XL6XmqttReconnectAttempt* attempt, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, xstrview origin,
    const xhttpfield* headers, size_t fieldCount);
bool xl6XmqttReconnectAttemptWssConnect(XL6XmqttReconnectAttempt* attempt, xvalue* remote,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptWssDial(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptWssDialAddresses(XL6XmqttReconnectAttempt* attempt, xvalue* addresses,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview authority, xstrview target, xstrview origin,
    const xhttpfield* headers, size_t fieldCount, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptWssConnectUri(XL6XmqttReconnectAttempt* attempt, xvalue* resolver, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, xtlsidentity* identity, xtlsresume* resume);
bool xl6XmqttReconnectAttemptWssConnectUriDirect(XL6XmqttReconnectAttempt* attempt, xstrview uri,
    const XL6XmqttClientConfig* config, const XL6XmqttWsConnectOptions* ws, const XL6XmqttClientTlsOptions* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, xstrview origin, const xhttpfield* headers,
    size_t fieldCount, xtlsidentity* identity, xtlsresume* resume);

int xl6XmqttClientLeaseAllocate(XL6XmqttClientLease**);
void xl6XmqttClientLeaseRollback(XL6XmqttClientLease*);
int xl6XmqttReconnectAcquire(XL6_ForeignView*, XL6XmqttClientLease*);
bool xl6XmqttClientLeaseRelease(XL6XmqttClientLease*);
uint64 xl6XmqttClientLeaseGeneration(const XL6XmqttClientLease*);
int xl6XmqttClientLeaseInfo(XL6XmqttClientLease*, xmqttclientinfo*);
int xl6XmqttClientLeaseReady(XL6XmqttClientLease*, xfuture**);
int xl6XmqttClientLeaseTake(XL6XmqttClientLease*, const xmqttmessage**);
int xl6XmqttClientLeaseTakeAuth(XL6XmqttClientLease*, xmqttauthticket**);
int xl6XmqttClientLeaseTlsResumeInfo(XL6XmqttClientLease*, xmqttclienttlsresumeinfo*);
int xl6XmqttClientLeaseTakeTlsResume(XL6XmqttClientLease*, xtlsresume**);
int xl6XmqttClientLeaseWsInfo(XL6XmqttClientLease*, xmqttclientwsconnectinfo*);
bool xl6XmqttClientLeaseAbort(XL6XmqttClientLease*);
xwaitresult xl6XmqttClientLeasePollRetired(XL6XmqttClientLease*);
xwaitresult xl6XmqttClientLeaseWaitFor(XL6XmqttClientLease*, int64);
int xl6XmqttClientLeasePublish(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeasePublishAsync(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseSubscribe(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseSubscribeAsync(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseUnsubscribe(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseUnsubscribeAsync(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseDisconnect(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseDisconnectAsync(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseReauthenticate(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
int xl6XmqttClientLeaseReauthenticateAsync(XL6XmqttClientLease*, XL6XmqttPacket*, XL6XmqttProperties*, XL6XmqttClientResult*, int64);
#endif
