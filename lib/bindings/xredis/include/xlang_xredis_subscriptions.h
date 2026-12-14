#ifndef XLANG_XREDIS_SUBSCRIPTIONS_H
#define XLANG_XREDIS_SUBSCRIPTIONS_H

/* Included by xlang_xredis_client.h after the subscriber declarations. */
extern const XL6_ForeignViewDescriptorV1 xl6RedisSubscriptionsPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSubscriptionSnapshotPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisSubscriptionReplayPolicy;

static inline int xl6RedisSubscriptionsConfigInit(xredissubscriptionsconfig* config)
{
    return xredisSubscriptionsConfigInit(config);
}

static inline int xl6RedisSubscriptionsCreate(const xredissubscriptionsconfig* config, xredissubscriptions** output)
{
    return xredisSubscriptionsCreate(config, output) ? 0 : -1;
}

static inline int xl6RedisSubscriptionsRetain(xredissubscriptions* store, xredissubscriptions** output)
{
    if (!xredisSubscriptionsRetain(store)) return -1;
    *output = store;
    return 0;
}

static inline int xl6RedisSubscriptionsApply(xredissubscriptions* store, xredispubsubcommand command,
    const xbytesview* names, size_t count, uint64* revision)
{
    /* A non-accepted admission publishes no revision. Never read that slot. */
    *revision = 0;
    return xredisSubscriptionsApply(store, command, names, count, revision);
}

static inline int xl6RedisSubscriptionsInfo(xredissubscriptions* store, xredissubscriptionsinfo* output)
{
    return xredisSubscriptionsInfo(store, output);
}

static inline int xl6RedisSubscriptionsSnapshot(xredissubscriptions* store, xredissubscriptionsnapshot** output)
{
    return xredisSubscriptionsSnapshot(store, output) ? 0 : -1;
}

static inline int xl6RedisSubscriptionSnapshotRetain(xredissubscriptionsnapshot* snapshot,
    xredissubscriptionsnapshot** output)
{
    if (!xredisSubscriptionSnapshotRetain(snapshot)) return -1;
    *output = snapshot;
    return 0;
}

static inline int xl6RedisSubscriptionSnapshotInfo(const xredissubscriptionsnapshot* snapshot,
    xredissubscriptionsinfo* output)
{
    return xredisSubscriptionSnapshotInfo(snapshot, output);
}

static inline void xl6RedisSubscriptionSnapshotAt(const xredissubscriptionsnapshot* snapshot, size_t index,
    int* found, unsigned* family, xbytesview* name)
{
    xredissubscriptionview view;
    *found = xredisSubscriptionSnapshotAt(snapshot, index, &view);
    *family = *found ? (unsigned)view.Family : 0;
    *name = *found ? view.Name : (xbytesview){0};
}

/* A caller-owned slot lets create preserve the complete admission status.
 * Only a successful create installs a native owner. */
typedef struct XL6RedisSubscriptionReplay {
    xredissubscriptionreplay* Native;
} XL6RedisSubscriptionReplay;

typedef struct XL6RedisSubscriptionReplayResult {
    size_t Size;
    xredissubscriptionstatus Status;
    xredisrequeststatus NativeStatus;
    uint64 Revision;
    size_t Acknowledged, Batches;
    uint64 Subscriptions, ShardSubscriptions;
    bool HasErrorReply, HasCause;
} XL6RedisSubscriptionReplayResult;

static inline int xl6RedisSubscriptionReplayConfigInit(xredissubscriptionreplayconfig* config)
{
    return xredisSubscriptionReplayConfigInit(config);
}

int xl6RedisSubscriptionReplayAllocate(XL6RedisSubscriptionReplay** output);
int xl6RedisSubscriptionReplayCreate(XL6RedisSubscriptionReplay* replay, xredissubscriptions* store,
    XL6RedisClient* client, const xredissubscriptionreplayconfig* config, int* admission);
int xl6RedisSubscriptionReplayStep(XL6RedisSubscriptionReplay* replay);
int xl6RedisSubscriptionReplayPending(XL6RedisSubscriptionReplay* replay, XL6RedisRequest* request, int* present);
int xl6RedisSubscriptionReplayResult(XL6RedisSubscriptionReplay* replay, XL6RedisSubscriptionReplayResult* output);
int xl6RedisSubscriptionReplayErrorReply(XL6RedisSubscriptionReplay* replay, xredisreply** output);
bool xl6RedisSubscriptionReplayRaiseCause(XL6RedisSubscriptionReplay* replay);
bool xl6RedisSubscriptionReplayCancel(XL6RedisSubscriptionReplay* replay);
void xl6RedisSubscriptionReplayDestroy(XL6RedisSubscriptionReplay* replay);

#endif
