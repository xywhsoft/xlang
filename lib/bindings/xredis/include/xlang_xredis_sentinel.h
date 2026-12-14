#ifndef XLANG_XREDIS_SENTINEL_H
#define XLANG_XREDIS_SENTINEL_H

typedef struct XL6RedisDiscovery XL6RedisDiscovery;
typedef struct XL6RedisSentinelConfig {
    size_t Size, SeedCount, PreferredSeed, MaxRounds, MaxServiceBytes, MaxHostBytes;
    int64 Timeout, SeedTimeout, RetryDelay;
    xredisprotocol Protocol;
    xredisrolelimits Role;
} XL6RedisSentinelConfig;

typedef struct XL6RedisSentinelResult {
    size_t Size;
    xredissentinelstatus Status;
    uint16 Port;
    size_t PreferredSeed, Rounds, SeedAttempts, MasterAttempts, UnknownReplies, StaleReplies;
    bool ReadyObserved, RequestObserved;
    xredisreadystatus ReadyStatus;
    xredisrequeststatus RequestStatus;
} XL6RedisSentinelResult;

typedef struct XL6RedisDiscoveryHandlers {
    unsigned int (*Seed)(XL6RedisPoolConnectAttempt*, void*);
    unsigned int (*Master)(XL6RedisPoolConnectAttempt*, void*);
    void* Data;
} XL6RedisDiscoveryHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6RedisDiscoveryPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisDiscoveryPendingPolicy;

int xl6RedisSentinelConfigInit(XL6RedisSentinelConfig* output);
int xl6RedisSentinelEndpoint(XL6RedisPoolConnectAttempt* attempt, uint16* port, xbytesview* host);
int xl6RedisSentinelDiscoveryCreate(xvalue* engine, const XL6RedisSentinelConfig* config, xbytesview service,
    const XL6RedisDiscoveryHandlers* handlers, const XL6RedisPoolOwner* owner, XL6RedisDiscovery** output);
int xl6RedisSentinelDiscoveryStep(XL6RedisDiscovery* discovery);
int xl6RedisSentinelDiscoveryPending(XL6RedisDiscovery* discovery, xfuture** output);
int xl6RedisSentinelDiscoveryNextWake(XL6RedisDiscovery* discovery, double* output);
int xl6RedisSentinelDiscoveryResult(XL6RedisDiscovery* discovery, XL6RedisSentinelResult* result, xbytesview* host);
int xl6RedisSentinelDiscoveryTakeClient(XL6RedisDiscovery* discovery, XL6RedisClient** output);
bool xl6RedisSentinelDiscoveryCancel(XL6RedisDiscovery* discovery);
void xl6RedisSentinelDiscoveryDestroy(XL6RedisDiscovery* discovery);

typedef struct XL6RedisSentinelPoolConfig {
    size_t Size;
    XL6RedisSentinelConfig Discovery;
    size_t MaxConnecting;
    int64 RetryMin, RetryMax;
} XL6RedisSentinelPoolConfig;

typedef struct XL6RedisSentinelPoolEvent XL6RedisSentinelPoolEvent;
typedef struct XL6RedisSentinelPoolHandlers {
    unsigned int (*Seed)(XL6RedisPoolConnectAttempt*, void*);
    unsigned int (*Master)(XL6RedisPoolConnectAttempt*, void*);
    void (*Notify)(XL6RedisSentinelPoolEvent*, void*);
    void (*Drop)(void*);
    void* Data;
} XL6RedisSentinelPoolHandlers;

int xl6RedisSentinelPoolConfigInit(XL6RedisSentinelPoolConfig* output);
int xl6RedisSentinelPoolCreate(xvalue* engine, uint64 affinity, size_t count, const xredispoolconfig* config,
    const XL6RedisSentinelPoolConfig* options, xbytesview service, XL6RedisPoolSlot* slot,
    const XL6RedisSentinelPoolHandlers* handlers, const XL6RedisPoolOwner* owner);
int xl6RedisSentinelPoolRefresh(XL6RedisPool* pool, int* admission);
int xl6RedisSentinelPoolSetRefreshInterval(XL6RedisPool* pool, int64 interval, int* admission);
int xl6RedisSentinelPoolInfo(XL6RedisPool* pool, xredissentinelpoolinfo* info);
int xl6RedisSentinelEventConfigInit(xredissentineleventconfig* output);
int xl6RedisSentinelPoolListen(XL6RedisPool* pool, const xredissentineleventconfig* config, int* admission);
int xl6RedisSentinelPoolEventInfo(XL6RedisPool* pool, xredissentineleventinfo* info);
int xl6RedisSentinelPoolEventSnapshot(XL6RedisSentinelPoolEvent* event, xredissentinelpoolinfo* info);
int xl6RedisSentinelPoolEventRetain(XL6RedisSentinelPoolEvent* event, XL6RedisPool** output);

#endif
