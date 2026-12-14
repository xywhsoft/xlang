#ifndef XLANG_XREDIS_TRACKING_H
#define XLANG_XREDIS_TRACKING_H

typedef struct XL6RedisTrackingConfig {
    size_t Size;
    bool Enabled;
    uint32 Flags;
    int64 Redirect;
} XL6RedisTrackingConfig;

typedef struct XL6RedisTrackingResult {
    XL6RedisRequestResult Request;
    uint64 Sequence;
} XL6RedisTrackingResult;

typedef struct XL6RedisCachingResult {
    XL6RedisTrackingResult Query, Control;
    bool ControlReceived;
} XL6RedisCachingResult;

/* Key indices refer to the original immutable Reply supplied to eventRead. */
typedef struct XL6RedisTrackingEvent {
    xredistrackingeventkind Kind;
    size_t FirstKey, Keys;
    uint64 Redirect;
} XL6RedisTrackingEvent;

extern const XL6_ForeignViewDescriptorV1 xl6RedisTrackingRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisCachingRequestPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisTrackingPushPolicy;

int xl6RedisTrackingConfigInit(XL6RedisTrackingConfig* output);
int xl6RedisClientTrackingObserve(XL6RedisClient* client, size_t maxBytes, int* admission);
int xl6RedisClientTrackingInfo(XL6RedisClient* client, xredistrackinginfo* info);
int xl6RedisClientTrackingConfigureAsync(XL6RedisClient* client, const XL6RedisTrackingConfig* config,
    const xbytesview* prefixes, size_t count, int64 timeout, XL6RedisRequest* request);
int xl6RedisClientTrackingCall(XL6RedisClient* client, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisClientTrackingCallAsync(XL6RedisClient* client, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisClientCachingCall(XL6RedisClient* client, bool caching, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisClientCachingCallAsync(XL6RedisClient* client, bool caching, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request);
int xl6RedisTrackingPoll(XL6RedisRequest* request, XL6RedisTrackingResult* output);
int xl6RedisCachingPoll(XL6RedisRequest* request, XL6RedisCachingResult* output);
int xl6RedisCachingControlReply(XL6RedisRequest* request, xredisreply** output);
bool xl6RedisCachingControlRaiseCause(XL6RedisRequest* request);
int xl6RedisTrackingPushAllocate(xredistrackingpush** output);
void xl6RedisTrackingPushClear(xredistrackingpush* push);
void xl6RedisTrackingPushDestroy(xredistrackingpush* push);
int xl6RedisClientTrackingTake(XL6RedisClient* client, xredistrackingpush* push, bool* found);
int xl6RedisTrackingPushTakeReply(xredistrackingpush* push, xredisreply** output);
void xl6RedisTrackingEventRead(const xredisreply* reply, int* status, XL6RedisTrackingEvent* output);

#endif
