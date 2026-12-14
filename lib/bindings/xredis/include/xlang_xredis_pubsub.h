#ifndef XLANG_XREDIS_PUBSUB_H
#define XLANG_XREDIS_PUBSUB_H

#include "xlang_xredis_reply.h"

static inline int xl6RedisPubSubCommandSize(xredispubsubcommand command, const xbytesview* names,
    size_t count, size_t* required)
{
    return xredisPubSubCommandSize(command, names, count, required);
}

static inline int xl6RedisPubSubCommandWrite(void* output, size_t capacity, xredispubsubcommand command,
    const xbytesview* names, size_t count, size_t* written)
{
    return xredisPubSubCommandWrite(output, capacity, command, names, count, written);
}

/* The input Reply owns PayloadNode and any attributes. Only scalar metadata
 * and the three independently projected byte outputs cross the call. */
typedef struct XL6RedisPubSubEvent {
    xredispubsubkind Kind;
    xredisreplytype Envelope;
    uint32 Flags;
    uint64 Subscriptions;
    size_t PayloadNode;
} XL6RedisPubSubEvent;

static inline int xl6RedisPubSubProject(xredispubsubstatus status, const xredispubsubevent* event,
    XL6RedisPubSubEvent* output, xbytesview* channel, xbytesview* pattern, xbytesview* payload)
{
    if (status == XREDIS_PUBSUB_EVENT) {
        *output = (XL6RedisPubSubEvent){event->Kind, event->Envelope, event->Flags,
            event->Subscriptions, event->PayloadNode};
        *channel = event->Channel;
        *pattern = event->Pattern;
        *payload = event->Payload;
    } else {
        /* XRT leaves its output untouched. Never read that storage for a miss. */
        *output = (XL6RedisPubSubEvent){.PayloadNode = XREDIS_REPLY_NONE};
        *channel = *pattern = *payload = (xbytesview){0};
    }
    return status;
}

static inline void xl6RedisPubSubEventRead(const xredisreply* reply, int* result, XL6RedisPubSubEvent* output,
    xbytesview* channel, xbytesview* pattern, xbytesview* payload)
{
    xredispubsubevent event;
    xredispubsubstatus status = xredisPubSubEventRead(reply, &event);
    *result = xl6RedisPubSubProject(status, &event, output, channel, pattern, payload);
}

static inline void xl6RedisPubSubPongRead(const xredisreply* reply, const xbytesview* expected,
    int* result, XL6RedisPubSubEvent* output, xbytesview* payload)
{
    xredispubsubevent event;
    xredispubsubstatus status = xredisPubSubPongRead(reply, expected, &event);
    xbytesview channel, pattern;
    *result = xl6RedisPubSubProject(status, &event, output, &channel, &pattern, payload);
}

/* PING without an argument passes NULL. Even an empty explicit argument
 * passes a descriptor, so a scalar bulk echo and a simple PONG stay distinct. */
static inline void xl6RedisPubSubPongReadExpected(const xredisreply* reply, xbytesview expected,
    int* result, XL6RedisPubSubEvent* output, xbytesview* payload)
{
    xl6RedisPubSubPongRead(reply, &expected, result, output, payload);
}

#endif
