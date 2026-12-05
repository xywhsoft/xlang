#ifndef XLANG_XMQTT_RECONNECT_H
#define XLANG_XMQTT_RECONNECT_H

#include "xlang_xmqtt_client.h"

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

extern const XL6_ForeignViewDescriptorV1 xl6XmqttReconnectPolicy, xl6XmqttClientLeasePolicy;

int xl6XmqttReconnectDefaults(XL6XmqttReconnectConfig*);
int xl6XmqttReconnectAllocate(XL6XmqttReconnect**);
void xl6XmqttReconnectRollback(XL6XmqttReconnect*);
bool xl6XmqttReconnectStart(XL6XmqttReconnect*, xvalue*, XL6XmqttJournalPool*, uint64,
    const XL6XmqttReconnectConfig*, XL6XmqttPacket*, XL6XmqttReconnectFactory, void*, const XL6XmqttClientCallbackOwner*,
    XL6XmqttProperties*, XL6XmqttProperties*, xmqttreconnectnotify, void*, const XL6XmqttClientCallbackOwner*,
    xmqttclientnotify, void*, const XL6XmqttClientCallbackOwner*);
int xl6XmqttReconnectInfo(XL6XmqttReconnect*, xmqttreconnectinfo*);
int xl6XmqttReconnectEventInfo(xmqttreconnect*, xmqttreconnectinfo*);
bool xl6XmqttReconnectStop(XL6XmqttReconnect*);
xwaitresult xl6XmqttReconnectWaitFor(XL6XmqttReconnect*, int64);

int xl6XmqttReconnectAttemptConfig(XL6XmqttReconnectAttempt*, XL6XmqttClientConfig*);
xbytesview xl6XmqttReconnectAttemptClientId(const XL6XmqttReconnectAttempt*);
bool xl6XmqttReconnectAttemptCleanStart(const XL6XmqttReconnectAttempt*);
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
