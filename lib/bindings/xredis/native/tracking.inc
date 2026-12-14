/* The two typed results start with an ordinary request. The control result
 * in CLIENT CACHING has independent status, sequence, reply and cause. */
_Static_assert(offsetof(xredistrackingresult, Request) == 0, "Redis tracking request prefix");
_Static_assert(offsetof(xrediscachingresult, Query) == 0, "Redis caching query prefix");

int xl6RedisTrackingConfigInit(XL6RedisTrackingConfig* output)
{
    xredistrackingconfig config;
    if (!xredisTrackingConfigInit(&config)) return 0;
    *output = (XL6RedisTrackingConfig){config.Size, config.Enabled, config.Flags, config.Redirect};
    return 1;
}

int xl6RedisClientTrackingObserve(XL6RedisClient* client, size_t maxBytes, int* admission)
{
    *admission = xredisClientTrackingObserve(client->Native, maxBytes);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisClientTrackingInfo(XL6RedisClient* client, xredistrackinginfo* info)
{
    return xredisClientTrackingInfo(client->Native, info);
}

int xl6RedisClientTrackingConfigureAsync(XL6RedisClient* client, const XL6RedisTrackingConfig* config,
    const xbytesview* prefixes, size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredistrackingconfig native = {config->Size, config->Enabled, config->Flags, config->Redirect,
        count ? prefixes : NULL, count};
    xredisadmission status = xredisClientTrackingConfigureAsync(client->Native, &native, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientTrackingCall(XL6RedisClient* client, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientTrackingCall(client->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientTrackingCallAsync(XL6RedisClient* client, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientTrackingCallAsync(client->Native, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientCachingCall(XL6RedisClient* client, bool caching, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientCachingCall(client->Native, caching, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisClientCachingCallAsync(XL6RedisClient* client, bool caching, const xbytesview* args, size_t count,
    int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisClientCachingCallAsync(client->Native, caching, args, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

static XL6RedisTrackingResult trackingResult(const xredistrackingresult* result)
{
    return (XL6RedisTrackingResult){requestResult(&result->Request), result->Sequence};
}

int xl6RedisTrackingPoll(XL6RedisRequest* request, XL6RedisTrackingResult* output)
{
    *output = (XL6RedisTrackingResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredistrackingresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = trackingResult(result);
    return 1;
}

int xl6RedisCachingPoll(XL6RedisRequest* request, XL6RedisCachingResult* output)
{
    *output = (XL6RedisCachingResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xrediscachingresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisCachingResult){trackingResult(&result->Query), trackingResult(&result->Control),
        result->ControlReceived};
    return 1;
}

int xl6RedisCachingControlReply(XL6RedisRequest* request, xredisreply** output)
{
    *output = NULL;
    const xrediscachingresult* result = resolved(request->Future);
    if (!result) return -1;
    xredisreply* reply = result->Control.Request.Reply;
    return reply ? xl6RedisReplyRetain(reply, output) : 0;
}

bool xl6RedisCachingControlRaiseCause(XL6RedisRequest* request)
{
    const xrediscachingresult* result = resolved(request->Future);
    return result && raiseCause(result->Control.Request.Cause);
}

int xl6RedisTrackingPushAllocate(xredistrackingpush** output)
{
    *output = xrtCalloc(1, sizeof(**output));
    return *output ? 0 : -1;
}

void xl6RedisTrackingPushClear(xredistrackingpush* push)
{
    if (push->Reply) xredisReplyRelease(push->Reply);
    *push = (xredistrackingpush){0};
}

void xl6RedisTrackingPushDestroy(xredistrackingpush* push)
{
    if (!push) return;
    xl6RedisTrackingPushClear(push);
    xrtFree(push);
}

int xl6RedisClientTrackingTake(XL6RedisClient* client, xredistrackingpush* push, bool* found)
{
    if (push->Reply) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "take or clear the previous tracking push");
        return 0;
    }
    /* An empty queue preserves the ambient error. A disabled observer fails. */
    xerror* saved = xrtTakeError();
    *found = xredisClientTrackingTake(client->Native, push);
    if (!*found && xrtGetError()) {
        xrtErrorFree(saved);
        return 0;
    }
    if (saved) xrtSetErrorTake(saved);
    return 1;
}

int xl6RedisTrackingPushTakeReply(xredistrackingpush* push, xredisreply** output)
{
    *output = push->Reply;
    push->Reply = NULL;
    return 0;
}

void xl6RedisTrackingEventRead(const xredisreply* reply, int* status, XL6RedisTrackingEvent* output)
{
    xredistrackingevent event;
    *status = xredisTrackingEventRead(reply, &event);
    *output = *status == XREDIS_TRACKING_EVENT
        ? (XL6RedisTrackingEvent){event.Kind, event.FirstKey, event.Keys, event.Redirect}
        : (XL6RedisTrackingEvent){.FirstKey = XREDIS_REPLY_NONE};
}

static bool releaseTrackingPush(void* raw) { xl6RedisTrackingPushDestroy(raw); return true; }
REDIS_POLICY(TrackingRequest, "xredis.tracking.request", releaseRequest, 0);
REDIS_POLICY(CachingRequest, "xredis.caching.request", releaseRequest, 0);
REDIS_POLICY(TrackingPush, "xredis.tracking.push", releaseTrackingPush, 0);
