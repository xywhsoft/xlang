#ifndef XLANG_XREDIS_SESSION_H
#define XLANG_XREDIS_SESSION_H

/* Included after the private-client factory declarations in xlang_xredis_client.h. */
typedef struct XL6RedisSession XL6RedisSession;
typedef struct XL6RedisSessionSlot XL6RedisSessionSlot;
typedef struct XL6RedisSessionEvent XL6RedisSessionEvent;
typedef struct XL6RedisSessionConfig {
    size_t Size;
    xredisprotocol Protocol;
    xredissubscriptionreplayconfig Replay;
    int64 AttemptTimeout, RetryMin, RetryMax;
    uint32 MaxFailures;
} XL6RedisSessionConfig;

typedef struct XL6RedisSessionHandlers {
    void (*Connect)(XL6RedisPoolConnectAttempt*, void*);
    void (*Notify)(XL6RedisSessionEvent*, void*);
    void (*Drop)(void*);
    void* Data;
} XL6RedisSessionHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6RedisSessionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSessionSlotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSessionCurrentPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSessionClosedPolicy;

int xl6RedisSessionSlotAllocate(XL6RedisSessionSlot** output);
void xl6RedisSessionSlotDestroy(XL6RedisSessionSlot* slot);
int xl6RedisSessionSlotTake(XL6RedisSessionSlot* slot, XL6RedisSession** output);
bool xl6RedisSessionSlotRaiseAdmissionError(XL6RedisSessionSlot* slot);

int xl6RedisSubscriptionSessionConfigInit(XL6RedisSessionConfig* output);
int xl6RedisSubscriptionSessionCreate(xvalue* engine, uint64 affinity, xredissubscriptions* store,
    const XL6RedisSessionConfig* config, XL6RedisSessionSlot* slot,
    const XL6RedisSessionHandlers* handlers, const XL6RedisPoolOwner* owner);
int xl6RedisSubscriptionSessionRetain(XL6RedisSession* session, XL6RedisSession** output);
void xl6RedisSubscriptionSessionRelease(XL6RedisSession* session);
int xl6RedisSubscriptionSessionApply(XL6RedisSession* session, xredispubsubcommand command,
    const xbytesview* names, size_t count, uint64* revision);
int xl6RedisSubscriptionSessionInfo(XL6RedisSession* session, xredissubscriptionsessioninfo* info);
int xl6RedisSubscriptionSessionCurrent(XL6RedisSession* session, xredissubscriptionsessioncurrent* generation,
    int* admission);
bool xl6RedisSubscriptionSessionClose(XL6RedisSession* session);
int xl6RedisSubscriptionSessionClosed(XL6RedisSession* session, xfuture** result);
int xl6RedisSessionClosedPoll(xfuture* future, xredissubscriptionsessionclosed* output);

int xl6RedisSessionEventRetain(XL6RedisSessionEvent* event, XL6RedisSession** output);
int xl6RedisSessionEventInfo(XL6RedisSessionEvent* event, xredissubscriptionsessioninfo* output);

int xl6RedisSessionCurrentAllocate(xredissubscriptionsessioncurrent** output);
void xl6RedisSessionCurrentClear(xredissubscriptionsessioncurrent* generation);
void xl6RedisSessionCurrentDestroy(xredissubscriptionsessioncurrent* generation);
int xl6RedisSessionCurrentTakePush(xredissubscriptionsessioncurrent* generation, xredisreply** output);
int xl6RedisSessionCurrentInfo(xredissubscriptionsessioncurrent* generation, xredissubscriberinfo* info);
int xl6RedisSessionCurrentReadable(xredissubscriptionsessioncurrent* generation, XL6RedisRequest* signal);
int xl6RedisSessionCurrentTakeBatch(xredissubscriptionsessioncurrent* generation, XL6RedisReplyBatch* batch, size_t* taken);
int xl6RedisSessionCurrentClosed(xredissubscriptionsessioncurrent* generation, xfuture** output);

#endif
