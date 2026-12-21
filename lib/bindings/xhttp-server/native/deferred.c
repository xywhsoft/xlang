#include "xlang_http_service.h"

/* Queue entries own a promise and a copy of application data, never a connection
 * or request view. Only the engine worker freezes and commits the final reply. */
struct XL6ReplyJob {
    xpromise *promise;
    xstrview data;
    struct XL6ReplyJob *next;
};

struct XL6ReplyQueue {
    xmutex *lock;
    size_t count, limit;
    XL6ReplyJob *first, *last;
};

void xl6JobDrop(XL6ReplyJob *job)
{
    if (!job) return;
    if (job->promise) {
        if (!xrtPromiseDone(job->promise)) (void)xrtPromiseCancel(job->promise);
        xrtPromiseDestroy(job->promise);
    }
    xrtFree((void*)job->data.Data);
    xrtFree(job);
}

void xl6QueueDrop(XL6ReplyQueue *queue)
{
    if (!queue) return;
    while (queue->first) {
        XL6ReplyJob *item = queue->first;
        queue->first = item->next;
        xl6JobDrop(item);
    }
    xrtMutexDestroy(queue->lock);
    xrtFree(queue);
}

static bool closeQueue(void *p) { xl6QueueDrop(p); return true; }
static bool closeJob(void *p) { xl6JobDrop(p); return true; }

const XL6_ForeignViewDescriptorV1 xl6QueuePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.queue", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = closeQueue, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
const XL6_ForeignViewDescriptorV1 xl6JobPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.job", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = closeJob, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6QueueOpen(size_t limit, XL6ReplyQueue **output)
{
    *output = NULL;
    if (!limit || limit > 4096) return -1;
    XL6ReplyQueue *q = xrtCalloc(1, sizeof(*q));
    if (!q) return -1;
    q->limit = limit;
    q->lock = xrtMutexCreate();
    if (!q->lock) { xrtFree(q); return -1; }
    *output = q;
    return 0;
}

bool xl6QueueSubmit(XL6ReplyQueue *q, xhttpconn *connection, xstrview data)
{
    if (data.Size > 256 * 1024 || !xrtMutexLock(q->lock)) return false;
    XL6ReplyJob *job = NULL;
    xfuture *future = NULL;
    bool accepted = false;
    if (q->count >= q->limit) goto done;
    job = xrtCalloc(1, sizeof(*job));
    if (!job) goto done;
    job->data.Data = xrtStrDupN(data.Data, data.Size);
    if (!job->data.Data) goto done;
    job->data.Size = data.Size;
    job->promise = xrtPromiseCreate(&future, NULL);
    if (!job->promise || !xrtHttpConnRespondFuture(connection, future)) goto done;
    if (q->last) q->last->next = job;
    else q->first = job;
    q->last = job;
    ++q->count;
    accepted = true;
done:
    xrtMutexUnlock(q->lock);
    if (future) xrtFutureDestroy(future);
    if (!accepted) xl6JobDrop(job);
    return accepted;
}

int xl6QueueTake(XL6ReplyQueue *q, XL6ReplyJob **output)
{
    *output = NULL;
    if (!xrtMutexLock(q->lock)) return -1;
    if (q->first) {
        *output = q->first;
        q->first = q->first->next;
        if (!q->first) q->last = NULL;
        (*output)->next = NULL;
        --q->count;
    }
    xrtMutexUnlock(q->lock);
    return 0;
}

xstrview xl6JobText(const XL6ReplyJob *job) { return job->data; }

bool xl6JobCancelled(const XL6ReplyJob *job)
{
    xcancel *token = xrtPromiseCancelToken(job->promise);
    bool cancelled = !token || xrtCancelRequested(token) || xrtPromiseDone(job->promise);
    if (token) xrtCancelDestroy(token);
    return cancelled;
}

static void freeReply(ptr value, ptr user)
{
    (void)user;
    xrtHttpReplyDestroy(value);
}

bool xl6JobReply(XL6ReplyJob *job, uint16 status, xstrview type, xbytesview body, xstrview fields)
{
    if (status < 200 || status > 599 || xl6JobCancelled(job)) return false;
    xhttpreply *reply = xrtHttpReplyCreate(status);
    if (!reply) return false;
    if ((!fields.Size || xrtHttpHeadersAddBlock(xrtHttpReplyEditHeaders(reply), fields, NULL)) &&
        xrtHttpReplySetBytes(reply, body, type) &&
        xrtPromiseResolveOwned(job->promise, reply, freeReply, NULL)) return true;
    xrtHttpReplyDestroy(reply);
    return false;
}

size_t xl6QueueCount(XL6ReplyQueue *q)
{
    if (!xrtMutexLock(q->lock)) return 0;
    size_t result = q->count;
    xrtMutexUnlock(q->lock);
    return result;
}

/* Publish the headers immediately; the producer remains independently owned. */
int xl6JobStreamWithConfig(XL6ReplyJob *job, const xhttpbodystreamconfig *config, xhttpbodystream **output)
{
    *output = NULL;
    if (xl6JobCancelled(job)) return -1;
    xhttpbodystream *stream = NULL;
    xhttpreply *reply = xrtHttpSseReplyCreate(config, &stream);
    if (!reply) return -1;
    if (!xrtPromiseResolveOwned(job->promise, reply, freeReply, NULL)) {
        xrtHttpReplyDestroy(reply);
        xrtHttpBodyStreamDestroy(stream);
        return -1;
    }
    *output = stream;
    return 0;
}

int xl6JobStream(XL6ReplyJob *job, xhttpbodystream **output)
{
    return xl6JobStreamWithConfig(job, NULL, output);
}

/* Hold both ends until their language handles take over, one at a time. */
struct XL6EventPair {
    xhttpreply *reply;
    xhttpbodystream *producer;
};

void xl6EventPairDrop(XL6EventPair *pair)
{
    if (!pair) return;
    xrtHttpReplyDestroy(pair->reply);
    xrtHttpBodyStreamDestroy(pair->producer);
    xrtFree(pair);
}

static bool closeEventPair(void *data)
{
    xl6EventPairDrop(data);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6EventPairPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.event-pair", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = closeEventPair
};

int xl6EventPairCreate(const xhttpbodystreamconfig *config, XL6EventPair **output)
{
    *output = NULL;
    XL6EventPair *pair = xrtCalloc(1, sizeof(*pair));
    if (!pair) return -1;
    pair->reply = xrtHttpSseReplyCreate(config, &pair->producer);
    if (!pair->reply) {
        xrtFree(pair);
        return -1;
    }
    *output = pair;
    return 0;
}

int xl6EventPairReply(XL6EventPair *pair, xhttpreply **output)
{
    *output = pair->reply;
    pair->reply = NULL;
    return *output ? 0 : -1;
}

int xl6EventPairProducer(XL6EventPair *pair, xhttpbodystream **output)
{
    *output = pair->producer;
    pair->producer = NULL;
    return *output ? 0 : -1;
}
