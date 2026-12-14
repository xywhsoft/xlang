#ifndef XLANG_XREDIS_POOL_H
#define XLANG_XREDIS_POOL_H

/* Included by xlang_xredis_client.h after the shared request declarations. */

typedef struct XL6RedisPool XL6RedisPool;
typedef struct XL6RedisPoolSlot XL6RedisPoolSlot;
typedef struct XL6RedisPoolConnectConfig {
    size_t Size;
    xredisprotocol Protocol;
    size_t MaxConnecting;
    int64 AttemptTimeout, RetryMin, RetryMax;
} XL6RedisPoolConnectConfig;

/* Callback-local storage. The created client never becomes a language view. */
typedef struct XL6RedisPoolConnectAttempt {
    size_t Slot;
    uint64 Attempt;
    int64 Timeout;
    xnetengine* Engine;
    xvalue* EngineHandle;
    xredisclient* Client;
} XL6RedisPoolConnectAttempt;

typedef struct XL6RedisPoolHandlers {
    void (*Connect)(XL6RedisPoolConnectAttempt*, void*);
    void (*Drop)(void*);
    void* Data;
} XL6RedisPoolHandlers;

typedef struct XL6RedisPoolOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6RedisPoolOwner;

int xl6RedisPoolConnectConfigInit(XL6RedisPoolConnectConfig* output);
int xl6RedisPoolConnectInfo(XL6RedisPool* pool, xredispoolconnectinfo* output);
int xl6RedisPoolConnect(xvalue* engine, uint64 affinity, size_t count, const xredispoolconfig* config,
    const XL6RedisPoolConnectConfig* options, XL6RedisPoolSlot* slot,
    const XL6RedisPoolHandlers* handlers, const XL6RedisPoolOwner* owner);
int xl6RedisSharedPoolConnect(xvalue* engine, uint64 affinity, size_t count, const xredispoolconfig* config,
    const XL6RedisPoolConnectConfig* options, XL6RedisPoolSlot* slot,
    const XL6RedisPoolHandlers* handlers, const XL6RedisPoolOwner* owner);
#define xl6RedisPoolConnectDefault xl6RedisPoolConnect
#define xl6RedisSharedPoolConnectDefault xl6RedisSharedPoolConnect
bool xl6RedisAttemptConnectInit(XL6RedisPoolConnectAttempt* attempt, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptDialAddresses(XL6RedisPoolConnectAttempt* attempt, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptDial(XL6RedisPoolConnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const xredisclientdialconfig* dial,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsAuthDialAddressesV1(XL6RedisPoolConnectAttempt* attempt, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsAuthDialV1(XL6RedisPoolConnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsAuthConnectV1(XL6RedisPoolConnectAttempt* attempt, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, const XL6RedisClientTlsAuthConfigV1* auth, xvalue* identity,
    xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsDialAddresses(XL6RedisPoolConnectAttempt* attempt, xvalue* addresses, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsDial(XL6RedisPoolConnectAttempt* attempt, xvalue* resolver, xstrview host, uint16 port, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
bool xl6RedisAttemptTlsConnect(XL6RedisPoolConnectAttempt* attempt, xvalue* remote, uint64 affinity,
    const xredisclientconfig* config, const XL6RedisClientInitConfig* init, const XL6RedisClientTlsConfig* tls,
    xvalue* context, xstrview serverName, xstrview verifyName,
    xbytesview username, xbytesview password, xbytesview name);
typedef struct XL6RedisLeaseResult {
    xredisrequeststatus Status;
    bool HasLease;
} XL6RedisLeaseResult;

typedef struct XL6RedisAskingResult {
    XL6RedisRequestResult Query, Control;
    bool ControlReceived;
} XL6RedisAskingResult;

extern const XL6_ForeignViewDescriptorV1 xl6RedisPoolPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSharedPoolPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisPoolSlotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSharedPoolSlotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisLeasePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisLeaseClosedPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisLeaseRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisAskingRequestPolicy;

static inline int xl6RedisPoolConfigInit(xredispoolconfig* output)
{
    return xredisPoolConfigInit(output);
}

int xl6RedisPoolSlotAllocate(XL6RedisPoolSlot** output);
void xl6RedisPoolSlotDestroy(XL6RedisPoolSlot* slot);
int xl6RedisPoolSlotTake(XL6RedisPoolSlot* slot, XL6RedisPool** output);
bool xl6RedisPoolSlotRaiseAdmissionError(XL6RedisPoolSlot* slot);
int xl6RedisPoolCreate(xvalue* engine, uint64 affinity, XL6RedisClient* const* clients,
    size_t count, const xredispoolconfig* config, XL6RedisPoolSlot* slot);
int xl6RedisSharedPoolCreate(xvalue* engine, uint64 affinity, XL6RedisClient* const* clients,
    size_t count, const xredispoolconfig* config, XL6RedisPoolSlot* slot);
int xl6RedisPoolRetain(XL6RedisPool* pool, XL6RedisPool** output);
void xl6RedisPoolRelease(XL6RedisPool* pool);
int xl6RedisPoolInfo(XL6RedisPool* pool, xredispoolinfo* output);
bool xl6RedisPoolClose(XL6RedisPool* pool);
int xl6RedisPoolClosed(XL6RedisPool* pool, xfuture** output);
int xl6RedisLeaseRetain(xredislease* lease, xredislease** output);
int xl6RedisLeaseClosed(xredislease* lease, xfuture** output);
int xl6RedisLeaseClosedPoll(xfuture* future, xredisleaseclosedresult* output);
int xl6RedisLeasePoll(XL6RedisRequest* request, XL6RedisLeaseResult* output);
int xl6RedisLeaseGet(XL6RedisRequest* request, xredislease** output);
int xl6RedisAskingPoll(XL6RedisRequest* request, XL6RedisAskingResult* output);
int xl6RedisAskingControlReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisAskingRaiseControlCause(XL6RedisRequest* request);
int xl6RedisPoolAcquire(XL6RedisPool* pool, int64 timeout, XL6RedisRequest* request);
int xl6RedisLeaseCall(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisLeaseAskingCall(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisSharedPoolCall(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisSharedPoolAskingCall(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisLeaseWatch(xredislease* lease, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request);
int xl6RedisLeaseTransaction(xredislease* lease, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisPoolAcquireAsync(XL6RedisPool* pool, int64 timeout, XL6RedisRequest* request);
int xl6RedisLeaseCallAsync(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisLeaseAskingCallAsync(xredislease* lease, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisSharedPoolCallAsync(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisSharedPoolAskingCallAsync(XL6RedisPool* pool, const xbytesview* args, size_t count, int64 timeout,
    XL6RedisRequest* request);
int xl6RedisLeaseWatchAsync(xredislease* lease, const xbytesview* args, size_t argc,
    const xrediswatchconfig* config,
    XL6RedisRequest* request);
int xl6RedisLeaseTransactionAsync(xredislease* lease, const xbytesview* args, size_t argc,
    const size_t* widths, size_t count, const xredistransactionconfig* config,
    int64 timeout, XL6RedisRequest* request);

/* Distinct C names keep the compiler's NULL and by-reference overloads
 * separate. The preprocessor selects the original call in both cases. */
#define xl6RedisPoolCreateDefault xl6RedisPoolCreate
#define xl6RedisSharedPoolCreateDefault xl6RedisSharedPoolCreate
#define xl6RedisLeaseWatchDefault xl6RedisLeaseWatch
#define xl6RedisLeaseWatchAsyncDefault xl6RedisLeaseWatchAsync
#define xl6RedisLeaseTransactionDefault xl6RedisLeaseTransaction
#define xl6RedisLeaseTransactionAsyncDefault xl6RedisLeaseTransactionAsync

#endif
