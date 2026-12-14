int xl6RedisSubscriptionReplayAllocate(XL6RedisSubscriptionReplay** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

int xl6RedisSubscriptionReplayCreate(XL6RedisSubscriptionReplay* replay, xredissubscriptions* store,
    XL6RedisClient* client, const xredissubscriptionreplayconfig* config, int* admission)
{
    if (replay->Native) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "subscription replay already created");
        return 0;
    }
    *admission = xredisSubscriptionReplayCreate(store, client->Native, config, &replay->Native);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisSubscriptionReplayStep(XL6RedisSubscriptionReplay* replay)
{
    return xredisSubscriptionReplayStep(replay->Native);
}

int xl6RedisSubscriptionReplayPending(XL6RedisSubscriptionReplay* replay, XL6RedisRequest* request, int* present)
{
    if (!replay->Native || request->Future) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE,
            "pending requires an initialized replay and an empty subscriber request");
        return 0;
    }
    /* The observer may have completed since Step. Leave the caller's slot
     * intact in that case. A retained observer remains valid after Destroy. */
    xfuture* future = xredisSubscriptionReplayPending(replay->Native);
    *present = future != NULL;
    if (future) {
        xrtErrorFree(request->AdmissionError);
        request->AdmissionError = NULL;
        request->Future = future;
    }
    return 1;
}

int xl6RedisSubscriptionReplayResult(XL6RedisSubscriptionReplay* replay, XL6RedisSubscriptionReplayResult* output)
{
    xredissubscriptionreplayresult result = {.Size = sizeof(result)};
    if (!xredisSubscriptionReplayResult(replay->Native, &result)) return 0;
    *output = (XL6RedisSubscriptionReplayResult){result.Size, result.Status, result.NativeStatus,
        result.Revision, result.Acknowledged, result.Batches, result.Subscriptions, result.ShardSubscriptions,
        result.ErrorReply != NULL, result.Cause != NULL};
    return 1;
}

int xl6RedisSubscriptionReplayErrorReply(XL6RedisSubscriptionReplay* replay, xredisreply** output)
{
    *output = NULL;
    xredissubscriptionreplayresult result = {.Size = sizeof(result)};
    if (!xredisSubscriptionReplayResult(replay->Native, &result)) return -1;
    return result.ErrorReply ? xl6RedisReplyRetain(result.ErrorReply, output) : 0;
}

bool xl6RedisSubscriptionReplayRaiseCause(XL6RedisSubscriptionReplay* replay)
{
    xredissubscriptionreplayresult result = {.Size = sizeof(result)};
    return xredisSubscriptionReplayResult(replay->Native, &result) && raiseCause(result.Cause);
}

bool xl6RedisSubscriptionReplayCancel(XL6RedisSubscriptionReplay* replay)
{
    return xredisSubscriptionReplayCancel(replay->Native);
}

void xl6RedisSubscriptionReplayDestroy(XL6RedisSubscriptionReplay* replay)
{
    if (!replay) return;
    xredisSubscriptionReplayDestroy(replay->Native);
    xrtFree(replay);
}

static bool releaseSubscriptions(void* raw) { xredisSubscriptionsRelease(raw); return true; }
static bool releaseSnapshot(void* raw) { xredisSubscriptionSnapshotRelease(raw); return true; }
static bool destroyReplay(void* raw) { xl6RedisSubscriptionReplayDestroy(raw); return true; }

REDIS_POLICY(Subscriptions, "xredis.subscriptions", releaseSubscriptions, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(SubscriptionSnapshot, "xredis.subscription.snapshot", releaseSnapshot, XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF);
REDIS_POLICY(SubscriptionReplay, "xredis.subscription.replay", destroyReplay, 0);
