#include "reference.h"
#include <string.h>

void xredisBenchHeap(RedisHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (RedisHeap){heap.AllocCount, heap.ReallocCount};
}

double xredisBenchRun(void* buffer, size_t capacity, bool write, size_t count)
{
    const xbytesview args[] = {
        {(const uint8*)"SET", 3}, {(const uint8*)"k", 1}, {(const uint8*)"A\0\r\nB", 5}
    };
    size_t bytes = 0;
    double start = xrtTimer();
    if (write) {
        for (size_t i = 0; i < count; ++i)
            if (!xredisCommandWrite(buffer, capacity, args, 3, &bytes) || bytes != 31) return -1;
    } else {
        for (size_t i = 0; i < count; ++i)
            if (!xredisCommandSize(args, 3, &bytes) || bytes != 31) return -1;
    }
    return xrtTimer() - start;
}

static xredisreadaction countEvent(const xredisreadevent* event, void* user)
{
    if (event->Kind == XREDIS_READ_DATA) ++*(size_t*)user;
    return XREDIS_READ_NEXT;
}

double xredisBenchEvents(xbytesview input, size_t count)
{
    xredisreader* reader = NULL;
    size_t fragments = 0;
    double start = xrtTimer();
    if (!xredisReaderCreate(NULL, countEvent, &fragments, &reader)) return -1;
    for (size_t i = 0; i < count; ++i) {
        size_t consumed = 0;
        if (xredisReaderFeed(reader, input, &consumed) != XREDIS_READER_READY || consumed != input.Size) {
            xredisReaderDestroy(reader);
            return -1;
        }
    }
    bool ok = xredisReaderFinish(reader);
    if (!xredisReaderDestroy(reader) || !ok || fragments != 2 * count) return -1;
    return xrtTimer() - start;
}

double xredisBenchReplies(xbytesview input, size_t count)
{
    xredisreplyreader* reader = NULL;
    double start = xrtTimer();
    if (!xredisReplyReaderCreate(NULL, &reader)) return -1;
    for (size_t i = 0; i < count; ++i) {
        xredisreply* reply = NULL;
        size_t consumed = 0;
        xredisreplyinfo info = {.Size = sizeof(info)};
        bool ok = xredisReplyReaderFeed(reader, input, &consumed, &reply) == XREDIS_REPLY_READY &&
            consumed == input.Size && xredisReplyInfo(reply, &info) && info.Nodes == 3;
        xredisReplyRelease(reply);
        if (!ok) {
            xredisReplyReaderDestroy(reader);
            return -1;
        }
    }
    bool ok = xredisReplyReaderFinish(reader);
    xredisReplyReaderDestroy(reader);
    return ok ? xrtTimer() - start : -1;
}

double xredisBenchGet(const xredisreply* reply, size_t count)
{
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xredisreplyvalue value;
        if (!xredisReplyGet(reply, 2, &value) || value.Type != XREDIS_REPLY_BULK_STRING ||
            value.Data.Size != 4 || memcmp(value.Data.Data, "A\0B\xff", 4)) return -1;
    }
    return xrtTimer() - start;
}

double xredisBenchSubscribe(void* buffer, size_t capacity, size_t count)
{
    const xbytesview names[] = {XRT_BYTES_LITERAL("one"), XRT_BYTES_LITERAL("A\0B")};
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        size_t size, written;
        if (!xredisPubSubCommandSize(XREDIS_PUBSUB_CMD_SUBSCRIBE, names, 2, &size) || size != 37 ||
            !xredisPubSubCommandWrite(buffer, capacity, XREDIS_PUBSUB_CMD_SUBSCRIBE, names, 2, &written) ||
            written != size) return -1;
    }
    return xrtTimer() - start;
}

double xredisBenchMessage(const xredisreply* reply, size_t count)
{
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xredispubsubevent event;
        if (xredisPubSubEventRead(reply, &event) != XREDIS_PUBSUB_EVENT || event.Kind != XREDIS_PUBSUB_PMESSAGE ||
            event.Channel.Size != 4 || memcmp(event.Channel.Data, "chan", 4) ||
            event.Pattern.Size != 2 || memcmp(event.Pattern.Data, "c*", 2) ||
            event.Payload.Size != 3 || memcmp(event.Payload.Data, "A\0B", 3)) return -1;
    }
    return xrtTimer() - start;
}

double xredisBenchPong(const xredisreply* reply, size_t count)
{
    const xbytesview expected = XRT_BYTES_LITERAL("A\0B");
    double start = xrtTimer();
    for (size_t i = 0; i < count; ++i) {
        xredispubsubevent event;
        if (xredisPubSubPongRead(reply, &expected, &event) != XREDIS_PUBSUB_EVENT ||
            event.Kind != XREDIS_PUBSUB_PONG || event.Payload.Size != 3 ||
            memcmp(event.Payload.Data, "A\0B", 3)) return -1;
    }
    return xrtTimer() - start;
}
