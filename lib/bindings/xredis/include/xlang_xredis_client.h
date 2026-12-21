#ifndef XLANG_XREDIS_CLIENT_H
#define XLANG_XREDIS_CLIENT_H

#include "xlang_xredis_reply.h"

/* Package-local XLIR identities with the original XRT layout. */
typedef xtlsstreamconfig XL6RedisTlsStreamConfig;
typedef xnetstreamconfig XL6RedisStreamConfig;

typedef struct XL6RedisClient XL6RedisClient;
typedef struct XL6RedisRequest XL6RedisRequest;

/* ConnectInit borrows the three byte views only during setup encoding. */
typedef struct XL6RedisClientInitConfig {
    size_t Size;
    xredisinitmode Mode;
    uint32 Flags, Database;
    int64 Timeout;
    size_t MaxWireBytes;
} XL6RedisClientInitConfig;

typedef struct XL6RedisReadyResult {
    xredisreadystatus Status;
    xredisinitstep Step;
    xredisprotocol Protocol;
    bool Negotiated, Downgraded, HasHello, HasCause;
} XL6RedisReadyResult;

typedef struct XL6RedisRequestResult {
    xredisrequeststatus Status;
    xredisdelivery Delivery;
    bool HasReply, HasCause;
} XL6RedisRequestResult;

extern const XL6_ForeignViewDescriptorV1 xl6RedisClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisReadyPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisClosedPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisRequestPolicy;

static inline int xl6RedisClientConfigInit(xredisclientconfig* config)
{
    return xredisClientConfigInit(config);
}

static inline int xl6RedisClientInitConfigInit(XL6RedisClientInitConfig* output)
{
    xredisclientinitconfig init;
    if (!xredisClientInitConfigInit(&init)) return 0;
    *output = (XL6RedisClientInitConfig){init.Size, init.Mode, init.Flags, init.Database,
        init.Timeout, init.MaxWireBytes};
    return 1;
}

static inline int xl6RedisClientDialConfigInit(xredisclientdialconfig* output)
{
    return xredisClientDialConfigInit(output);
}

int xl6RedisClientDial(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);
int xl6RedisClientDialAddresses(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientDialDefault(xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    uint64 affinity, const xredisclientconfig* config, const xredisclientdialconfig* dial, XL6RedisClient** result)
{
    return xl6RedisClientDial(engine, resolver, host, port, affinity, config, NULL, dial,
        (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

static inline int xl6RedisClientDialAddressesDefault(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const xredisclientdialconfig* dial, XL6RedisClient** result)
{
    return xl6RedisClientDialAddresses(engine, addresses, affinity, config, NULL, dial,
        (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientConnect(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, XL6RedisClient** result);
int xl6RedisClientConnectInit(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);
static inline int xl6RedisClientConnectInitDefault(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, XL6RedisClient** result)
{
    return xl6RedisClientConnectInit(engine, remote, affinity, config, NULL,
        (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

typedef struct XL6RedisClientTlsConfig {
    size_t Size;
    xtlsstreamconfig Stream;
    xredisclientdialconfig Dial;
    size_t MaxMetadataBytes, WriteBytes;
    bool ServerNameFromHost;
} XL6RedisClientTlsConfig;

typedef struct XL6RedisClientTlsAuthConfigV1 {
    size_t Size, MaxCertificates, MaxCertificateBytes, MaxTranscriptBytes;
    bool RequireCertificate;
} XL6RedisClientTlsAuthConfigV1;

static inline int xl6RedisClientTlsConfigInit(XL6RedisClientTlsConfig* output)
{
    xredisclienttlsconfig tls;
    if (!xredisClientTlsConfigInit(&tls)) return 0;
    *output = (XL6RedisClientTlsConfig){tls.Size, tls.Stream, tls.Dial, tls.MaxMetadataBytes,
        tls.WriteBytes, tls.ServerNameFromHost};
    return 1;
}

static inline int xl6RedisClientTlsAuthConfigInitV1(XL6RedisClientTlsAuthConfigV1* output)
{
    xtlsclientauthconfigv1 auth;
    xrtTlsClientAuthConfigInitV1(&auth);
    *output = (XL6RedisClientTlsAuthConfigV1){auth.Size, auth.MaxCertificates,
        auth.MaxCertificateBytes, auth.MaxTranscriptBytes, auth.RequireCertificate};
    return 1;
}

int xl6RedisClientTlsConnect(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsConnectDefault(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsConnect(engine, remote, affinity, config, NULL, tls, context,
        serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientTlsDial(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsDialDefault(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsDial(engine, resolver, host, port, affinity, config, NULL, tls, context,
        serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientTlsDialAddresses(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsDialAddressesDefault(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsDialAddresses(engine, addresses, affinity, config, NULL, tls, context,
        serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientTlsAuthConnectV1(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsAuthConnectV1Default(xvalue* engine, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsAuthConnectV1(engine, remote, affinity, config, NULL, tls, context,
        auth, identity, serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientTlsAuthDialV1(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsAuthDialV1Default(xvalue* engine, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsAuthDialV1(engine, resolver, host, port, affinity, config, NULL, tls, context,
        auth, identity, serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientTlsAuthDialAddressesV1(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name, XL6RedisClient** result);

static inline int xl6RedisClientTlsAuthDialAddressesV1Default(xvalue* engine, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName, XL6RedisClient** result)
{
    return xl6RedisClientTlsAuthDialAddressesV1(engine, addresses, affinity, config, NULL, tls, context,
        auth, identity, serverName, verifyName, (xbytesview){0}, (xbytesview){0}, (xbytesview){0}, result);
}

int xl6RedisClientRetain(XL6RedisClient* client, XL6RedisClient** result);
void xl6RedisClientRelease(XL6RedisClient* client);
int xl6RedisClientReady(XL6RedisClient* client, xfuture** result);
int xl6RedisClientClosed(XL6RedisClient* client, xfuture** result);
int xl6RedisClientInfo(XL6RedisClient* client, xredisclientinfo* info);
bool xl6RedisClientClose(XL6RedisClient* client);
int xl6RedisClientTakePush(XL6RedisClient* client, xredisreply** result);
int xl6RedisClientCall(XL6RedisClient* client, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisClientCallAsync(XL6RedisClient* client, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);

int xl6RedisReadyPoll(xfuture* future, XL6RedisReadyResult* output);
int xl6RedisReadyHello(xfuture* future, xredisreply** output);
bool xl6RedisReadyRaiseCause(xfuture* future);

int xl6RedisRequestAllocate(XL6RedisRequest** result);
void xl6RedisRequestDestroy(XL6RedisRequest* request);
void xl6RedisRequestClear(XL6RedisRequest* request);
int xl6RedisRequestWaitFor(XL6RedisRequest* request, int64 timeout);
bool xl6RedisRequestCancel(XL6RedisRequest* request);
int xl6RedisRequestPoll(XL6RedisRequest* request, XL6RedisRequestResult* output);
int xl6RedisRequestReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisRequestRaiseCause(XL6RedisRequest* request);
bool xl6RedisRequestRaiseAdmissionError(XL6RedisRequest* request);

typedef struct XL6RedisTransactionResult {
    XL6RedisRequestResult Request;
    xredistransactionexecution Execution;
    size_t Commands, Queued, QueueErrors;
    bool HasQueueError;
} XL6RedisTransactionResult;

typedef struct XL6RedisWatchResult {
    XL6RedisRequestResult Request;
    bool HasWatch;
} XL6RedisWatchResult;

extern const XL6_ForeignViewDescriptorV1 xl6RedisTransactionRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisWatchRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisWatchPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisWatchClosedPolicy;

static inline int xl6RedisClientTransactionConfigInit(xredistransactionconfig* output)
{
    return xredisClientTransactionConfigInit(output);
}

static inline int xl6RedisWatchConfigInit(xrediswatchconfig* output)
{
    return xredisWatchConfigInit(output);
}

int xl6RedisClientTransaction(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisClientTransactionAsync(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisClientWatch(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request);
int xl6RedisClientWatchAsync(XL6RedisClient* client, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request);
int xl6RedisWatchCall(xrediswatch* watch, const xbytesview* args, size_t argc,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisWatchCallAsync(xrediswatch* watch, const xbytesview* args, size_t argc,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisWatchCommit(xrediswatch* watch, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisWatchCommitAsync(xrediswatch* watch, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, int64 timeout, XL6RedisRequest* request);

int xl6RedisTransactionPoll(XL6RedisRequest* request, XL6RedisTransactionResult* output);
int xl6RedisTransactionQueueError(XL6RedisRequest* request, xredisreply** output);
int xl6RedisWatchStartPoll(XL6RedisRequest* request, XL6RedisWatchResult* output);
int xl6RedisWatchStartGet(XL6RedisRequest* request, xrediswatch** output);
int xl6RedisWatchRetain(xrediswatch* watch, xrediswatch** output);
int xl6RedisWatchClosed(xrediswatch* watch, xfuture** output);
int xl6RedisWatchClosedPoll(xfuture* future, xrediswatchclosedresult* output);

/* The NULL/record overload check cannot combine both array projections.
 * Give the omitted configuration a distinct spelling without a forwarding call. */
#define xl6RedisClientTransactionDefault xl6RedisClientTransaction
#define xl6RedisClientTransactionAsyncDefault xl6RedisClientTransactionAsync
#define xl6RedisClientWatchDefault xl6RedisClientWatch
#define xl6RedisClientWatchAsyncDefault xl6RedisClientWatchAsync

typedef struct XL6RedisSubscriberResult {
    XL6RedisRequestResult Request;
    size_t Acknowledged;
    uint64 Subscriptions, ShardSubscriptions;
} XL6RedisSubscriberResult;

typedef struct XL6RedisReplyBatch {
    size_t Capacity, Head, Pending;
    xredisreply* Replies[];
} XL6RedisReplyBatch;

extern const XL6_ForeignViewDescriptorV1 xl6RedisSubscriberRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSubscriberReadablePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisReplyBatchPolicy;

static inline int xl6RedisSubscriberConfigInit(xredissubscriberconfig* config)
{
    return xredisSubscriberConfigInit(config);
}

int xl6RedisSubscriberStart(XL6RedisClient* client, const xredissubscriberconfig* config, int* admission);
int xl6RedisSubscriberCommand(XL6RedisClient* client, xredispubsubcommand command, const xbytesview* names,
    size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisSubscriberCommandAsync(XL6RedisClient* client, xredispubsubcommand command, const xbytesview* names,
    size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisSubscriberInfo(XL6RedisClient* client, xredissubscriberinfo* info);
int xl6RedisSubscriberPoll(XL6RedisRequest* request, XL6RedisSubscriberResult* output);
int xl6RedisSubscriberReadable(XL6RedisClient* client, XL6RedisRequest* signal);
int xl6RedisSubscriberTakeBatch(XL6RedisClient* client, XL6RedisReplyBatch* batch, size_t* taken);
int xl6RedisReplyBatchAllocate(size_t capacity, XL6RedisReplyBatch** output);
int xl6RedisReplyBatchNext(XL6RedisReplyBatch* batch, xredisreply** output);
void xl6RedisReplyBatchClear(XL6RedisReplyBatch* batch);
void xl6RedisReplyBatchDestroy(XL6RedisReplyBatch* batch);

#include "xlang_xredis_subscriptions.h"
#include "xlang_xredis_pool.h"
#include "xlang_xredis_session.h"
#include "xlang_xredis_tracking.h"
#include "xlang_xredis_role.h"
#include "xlang_xredis_sentinel.h"
#include "xlang_xredis_cluster_topology.h"
#include "xlang_xredis_cluster_route.h"
#include "xlang_xredis_cluster_nodes.h"
#include "xlang_xredis_cluster_refresh.h"
#include "xlang_xredis_cluster_client.h"

#endif
