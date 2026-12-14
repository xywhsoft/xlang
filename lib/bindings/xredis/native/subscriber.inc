/* A subscriber permanently uses the existing client, queue and close barrier. */
_Static_assert(offsetof(xredissubscriberresult, Request) == 0, "Redis subscriber request prefix");

int xl6RedisSubscriberStart(XL6RedisClient* client, const xredissubscriberconfig* config, int* admission)
{
    *admission = xredisSubscriberStart(client->Native, config);
    return *admission != XREDIS_ADMISSION_ERROR;
}

int xl6RedisSubscriberInfo(XL6RedisClient* client, xredissubscriberinfo* info)
{
    return xredisSubscriberInfo(client->Native, info);
}

int xl6RedisSubscriberCommand(XL6RedisClient* client, xredispubsubcommand command, const xbytesview* names,
    size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSubscriberCommand(client->Native, command, names, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSubscriberCommandAsync(XL6RedisClient* client, xredispubsubcommand command, const xbytesview* names,
    size_t count, int64 timeout, XL6RedisRequest* request)
{
    if (!prepareRequest(request)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSubscriberCommandAsync(client->Native, command, names, count, timeout, &request->Future);
    if (status == XREDIS_ADMISSION_ERROR) request->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisSubscriberPoll(XL6RedisRequest* request, XL6RedisSubscriberResult* output)
{
    *output = (XL6RedisSubscriberResult){0};
    if (!request->Future || xrtFutureState(request->Future) == XFUTURE_PENDING) return 0;
    const xredissubscriberresult* result = resolved(request->Future);
    if (!result) return -1;
    *output = (XL6RedisSubscriberResult){requestResult(&result->Request), result->Acknowledged,
        result->Subscriptions, result->ShardSubscriptions};
    return 1;
}

/* A readability Future resolves with a NULL value. It neither grants a
 * reservation nor carries the ordinary request outcome. */
int xl6RedisSubscriberReadable(XL6RedisClient* client, XL6RedisRequest* signal)
{
    if (!prepareRequest(signal)) return XREDIS_ADMISSION_ERROR;
    xredisadmission status = xredisSubscriberReadable(client->Native, &signal->Future);
    if (status == XREDIS_ADMISSION_ERROR) signal->AdmissionError = xrtTakeError();
    return status;
}

int xl6RedisReplyBatchAllocate(size_t capacity, XL6RedisReplyBatch** output)
{
    if (!capacity || capacity > (SIZE_MAX - sizeof(**output)) / sizeof(xredisreply*)) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_CLIENT_ARGUMENT, "invalid subscriber batch capacity");
        return -1;
    }
    XL6RedisReplyBatch* batch = xrtMalloc(sizeof(*batch) + capacity * sizeof(xredisreply*));
    if (!batch) return -1;
    batch->Head = batch->Pending = 0;
    batch->Capacity = capacity;
    *output = batch;
    return 0;
}

int xl6RedisSubscriberTakeBatch(XL6RedisClient* client, XL6RedisReplyBatch* batch, size_t* taken)
{
    if (batch->Pending) {
        xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_CLIENT_STATE, "consume or clear the previous batch first");
        return 0;
    }
    /* Empty leaves both Taken and ambient error untouched. Distinguish that
     * outcome from a failed call without inspecting the client or its queue. */
    xerror* saved = xrtTakeError();
    size_t count = 0;
    bool ready = xredisSubscriberTakeBatch(client->Native, batch->Replies, batch->Capacity, &count);
    if (!ready && xrtGetError()) {
        xrtErrorFree(saved);
        return 0;
    }
    if (saved) xrtSetErrorTake(saved);
    batch->Head = 0;
    batch->Pending = count;
    *taken = count;
    return 1;
}

int xl6RedisReplyBatchNext(XL6RedisReplyBatch* batch, xredisreply** output)
{
    *output = NULL;
    if (batch->Pending) {
        *output = batch->Replies[batch->Head++];
        --batch->Pending;
    }
    return 0;
}

void xl6RedisReplyBatchClear(XL6RedisReplyBatch* batch)
{
    while (batch->Pending) {
        xredisReplyRelease(batch->Replies[batch->Head++]);
        --batch->Pending;
    }
}

void xl6RedisReplyBatchDestroy(XL6RedisReplyBatch* batch)
{
    if (!batch) return;
    xl6RedisReplyBatchClear(batch);
    xrtFree(batch);
}

static bool releaseBatch(void* raw) { xl6RedisReplyBatchDestroy(raw); return true; }

REDIS_POLICY(SubscriberRequest, "xredis.subscriber.request", releaseRequest, 0);
REDIS_POLICY(SubscriberReadable, "xredis.subscriber.readable", releaseRequest, 0);
REDIS_POLICY(ReplyBatch, "xredis.subscriber.batch", releaseBatch, 0);
