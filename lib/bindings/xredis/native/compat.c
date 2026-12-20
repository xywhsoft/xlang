/* Migration API for the redis package. All wire encoding and parsing use XREDIS. */
#include "xlang_xredis_compat.h"

#define RESP_LIMIT (64u * 1024u * 1024u)
#define RESP_NODES 100000u
#define RESP_DEPTH 64u

static void redisError(xerrkind kind, const char* message)
{
    xrtSetErrorInfo(kind, "xlang.extlib.redis", 0, message);
}

bool xl6RedisNativeArgs(xvalue* args)
{
    return args && xrtValueType(args) == XVALUE_ARRAY;
}

xvalue* xl6RedisNewArgs(void)
{
    return xrtValueArray();
}

bool xl6RedisAppendArg(xvalue* args, xvalue* item)
{
    return xrtValueArrayAppend(args, item);
}

/* Borrow payloads for this call only. Small commands need no view allocation. */
static bool encodeArgs(xvalue* args, xvalue** text, xbuffer** binary)
{
    xbytesview local[16], *views = local;
    size_t count, size;
    bool ok = false;
    xrtClearError();
    if (!xl6RedisNativeArgs(args)) {
        redisError(XERR_ARGUMENT, "RESP command requires an array");
        return false;
    }
    count = xrtValueCount(args);
    if (!count || count > RESP_NODES) {
        redisError(XERR_RANGE, "RESP command argument count is out of range");
        return false;
    }
    if (count > sizeof(local) / sizeof(local[0])) {
        views = xrtMalloc(count * sizeof(*views));
        if (!views) return false;
    }
    for (size_t i = 0; i < count; i++) {
        xvalue* item = xrtValueArrayAt(args, (int64)i);
        if (item && xrtValueType(item) == XVALUE_STRING) {
            xstrview s;
            if (!xrtValueGetString(item, &s)) goto done;
            views[i] = (xbytesview){(cbytes)s.Data, s.Size};
        } else if (binary && item && xrtValueType(item) == XVALUE_BYTES) {
            if (!xrtValueGetBytes(item, &views[i])) goto done;
        } else {
            redisError(XERR_TYPE, binary ? "RESP command arguments must be strings or bytes"
                                        : "RESP command arguments must be strings");
            goto done;
        }
    }
    if (!xredisCommandSize(views, count, &size)) goto done;
    if (size > RESP_LIMIT) {
        redisError(XERR_RANGE, "RESP command exceeds 64 MiB");
        goto done;
    }
    if (binary) {
        xbuffer* out = xrtBufferCreate();
        if (!out) goto done;
        if (!xrtBufferResize(out, size) || !xredisCommandWrite(out->Data, size, views, count, NULL)) {
            xrtBufferDestroy(out);
            goto done;
        }
        *binary = out;
        ok = true;
    } else {
        str out = xrtMalloc(size + 1u);
        if (!out) goto done;
        if (xredisCommandWrite(out, size, views, count, NULL)) {
            out[size] = 0;
            *text = xrtValueStringTake(&out, size);
            ok = *text != NULL;
        }
        xrtFree(out);
    }
done:
    if (views != local) xrtFree(views);
    return ok;
}

xvalue* xl6RedisEncode(xvalue* args)
{
    xvalue* result = NULL;
    return encodeArgs(args, &result, NULL) ? result : xrtValueNull();
}

void* xl6RedisEncodeBytes(xvalue* args)
{
    xbuffer* result = NULL;
    return encodeArgs(args, NULL, &result) ? result : NULL;
}

typedef struct redisFrame {
    xredisreader* reader;
    const uint8_t* input; /* borrowed only while Feed is on the stack */
    size_t used, reserved, pending, start, bulkEnd;
    bool build, oom, rejected;
    xvalue* arrays[RESP_DEPTH];
    xvalue* root;
} redisFrame;

static xvalue* blobValue(xbytesview data)
{
    xstrview text = {(const char*)data.Data, data.Size};
    return xrtUtf8Valid(text, NULL) ? xrtValueString(text) : xrtValueBytes(data);
}

/* Consume the payload even if only one of the two field insertions succeeds. */
static xvalue* taggedValue(xstrview name, xvalue* payload)
{
    if (!payload) return NULL;
    xvalue* object = xrtValueObject();
    xvalue* tag = object ? xrtValueString(name) : NULL;
    if (!tag || !xrtValueObjectSetTake(object, XRT_STR_LITERAL("type"), &tag) ||
        !xrtValueObjectSetTake(object, XRT_STR_LITERAL("value"), &payload)) {
        xrtValueRelease(tag);
        xrtValueRelease(payload);
        xrtValueRelease(object);
        return NULL;
    }
    return object;
}

static xvalue* finishValue(redisFrame* f, const xredisreadevent* event, size_t pos)
{
    if (event->Flags & XREDIS_REPLY_NULL_VALUE)
        return taggedValue(XRT_STR_LITERAL("null"), xrtValueRetain(xrtValueNull()));
    if (event->Type == XREDIS_REPLY_ARRAY) {
        xvalue* array = f->arrays[event->Depth];
        f->arrays[event->Depth] = NULL;
        return taggedValue(XRT_STR_LITERAL("array"), array);
    }
    if (event->Type == XREDIS_REPLY_INTEGER)
        return taggedValue(XRT_STR_LITERAL("integer"), xrtValueInt(event->Integer));

    /* RESP2 payloads end immediately before CRLF. Use the current buffer base
       even if a previous Feed saw another address before Buffer.append. */
    size_t size = (size_t)event->Length;
    xvalue* data = blobValue((xbytesview){f->input + (pos - 2u - size), size});
    if (event->Type == XREDIS_REPLY_SIMPLE_ERROR) return taggedValue(XRT_STR_LITERAL("error"), data);
    if (event->Type == XREDIS_REPLY_SIMPLE_STRING) return taggedValue(XRT_STR_LITERAL("simple"), data);
    return taggedValue(XRT_STR_LITERAL("bulk"), data);
}

static xredisreadaction frameEvent(const xredisreadevent* event, void* user)
{
    redisFrame* f = user;
    if (event->Kind == XREDIS_READ_DATA) return XREDIS_READ_NEXT;
    xredisreaderinfo info = {0};
    info.Size = sizeof(info);
    if (event->Depth >= RESP_DEPTH || !xredisReaderInfo(f->reader, &info))
        return XREDIS_READ_FAIL;
    size_t pos = (size_t)info.FrameBytes;
    bool hasValue = !(event->Flags & XREDIS_REPLY_NULL_VALUE);
    bool begin = event->Kind == XREDIS_READ_BEGIN;
    bool array = event->Type == XREDIS_REPLY_ARRAY && hasValue;

    /* Count children as soon as their header arrives. Each unseen sibling,
       including those in outer arrays, still needs at least "+\r\n". */
    if (begin) {
        --f->pending;
        if (array) {
            if (event->Length > RESP_NODES - f->reserved ||
                (event->Length && event->Depth + 1u >= RESP_DEPTH)) return XREDIS_READ_FAIL;
            f->start = pos;
            f->reserved += (size_t)event->Length;
            f->pending += (size_t)event->Length;
        } else if (event->Type == XREDIS_REPLY_BULK_STRING && hasValue) {
            if (pos > RESP_LIMIT - 2u || event->Length > RESP_LIMIT - 2u - pos)
                return XREDIS_READ_FAIL;
            pos += (size_t)event->Length + 2u;
            f->bulkEnd = pos;
        }
    } else {
        f->start = pos;
        f->bulkEnd = 0;
    }
    if (pos > RESP_LIMIT || f->pending > (RESP_LIMIT - pos) / 3u) return XREDIS_READ_FAIL;
    if (!f->build) return XREDIS_READ_NEXT;
    if (begin) {
        if (array && !(f->arrays[event->Depth] = xrtValueArray())) goto oom;
    } else {
        xvalue* item = finishValue(f, event, pos);
        if (!item) goto oom;
        if (!event->Depth) f->root = item;
        else if (!xrtValueArrayAppendTake(f->arrays[event->Depth - 1u], &item)) {
            xrtValueRelease(item);
            goto oom;
        }
    }
    return XREDIS_READ_NEXT;

oom:
    f->oom = true;
    return XREDIS_READ_FAIL;
}

static bool openFrame(redisFrame* f, bool build)
{
    xredisreaderconfig config;
    if (!xredisReaderConfigInit(&config)) return false;
    config.Protocol = XREDIS_RESP2;
    config.MaxDepth = RESP_DEPTH;
    config.MaxFrameBytes = config.MaxLineBytes = config.MaxBulkBytes = config.MaxFeedBytes = RESP_LIMIT;
    config.MaxValues = config.MaxContainerItems = RESP_NODES;
    f->reserved = f->pending = 1;
    f->build = build;
    return xredisReaderCreate(&config, frameEvent, f, &f->reader);
}

static void closeFrame(redisFrame* f)
{
    xredisReaderDestroy(f->reader);
    if (!f->build) return;
    for (size_t i = 0; i < RESP_DEPTH; ++i)
        if (f->arrays[i]) xrtValueRelease(f->arrays[i]);
    xrtValueRelease(f->root);
}

/* XREDIS can reject an impossible numeric prefix before CRLF, or a bad bulk
   terminator after one byte. The redis API reports those at the end of the
   line or the two-byte trailer. Remember the scan offset for fragmented input.
   A rejected reader is never resumed. */
static bool waitingForDelimiter(redisFrame* f, xbytesview input)
{
    if (input.Size == RESP_LIMIT) return false;
    if (f->bulkEnd) return input.Size < f->bulkEnd;
    if (f->start >= input.Size) return false;
    uint8_t type = input.Data[f->start];
    if (type != ':' && type != '$' && type != '*') return false;
    while (f->used < input.Size) {
        uint8_t c = input.Data[f->used];
        if (c == '\n') return false;
        if (c == '\r') return f->used + 1u == input.Size;
        ++f->used;
    }
    return true;
}

static bool feedFrame(redisFrame* f, xbytesview input)
{
    if (input.Size > RESP_LIMIT) {
        redisError(XERR_RANGE, "RESP reply exceeds 64 MiB");
        return false;
    }
    if ((!input.Data && input.Size) || input.Size < f->used) {
        redisError(XERR_ARGUMENT, "RESP frame requires an append-only buffer");
        return false;
    }
    if (f->rejected) {
        if (!waitingForDelimiter(f, input)) redisError(XERR_VALUE, "RESP reply is malformed");
        return false;
    }
    if (input.Size == f->used) return false;
    f->input = input.Data;
    size_t consumed = 0;
    xbytesview chunk = {input.Data + f->used, input.Size - f->used};
    xredisreadstatus status = xredisReaderFeed(f->reader, chunk, &consumed);
    f->input = NULL;
    f->used += consumed;
    if (status == XREDIS_READER_READY) return true;
    if (status == XREDIS_READER_MORE && input.Size < RESP_LIMIT) return false;
    xrtClearError();
    xredisreaderinfo info = {0};
    info.Size = sizeof(info);
    if (!f->oom && status == XREDIS_READER_ERROR && xredisReaderInfo(f->reader, &info) &&
        info.Error == XREDIS_READER_PROTOCOL) {
        f->rejected = true;
        f->used = f->start;
        if (waitingForDelimiter(f, input)) return false;
    }
    if (f->oom) redisError(XERR_MEMORY, "could not decode RESP reply");
    else redisError(XERR_VALUE, "RESP reply is malformed");
    return false;
}

static bool isComplete(xbytesview input)
{
    redisFrame f = {0};
    xrtClearError();
    if (!openFrame(&f, false)) return false;
    bool complete = feedFrame(&f, input);
    closeFrame(&f);
    return complete;
}

xvalue* xl6RedisDecodeBytes(xbytesview input)
{
    redisFrame f = {0};
    xvalue* result = NULL;
    xrtClearError();
    if (!openFrame(&f, true)) return xrtValueNull();
    if (feedFrame(&f, input)) {
        result = taggedValue(XRT_STR_LITERAL("reply"), f.root);
        f.root = NULL;
        if (result) {
            xvalue* rest = blobValue((xbytesview){input.Data + f.used, input.Size - f.used});
            if (!rest || !xrtValueObjectSetTake(result, XRT_STR_LITERAL("rest"), &rest)) {
                xrtValueRelease(rest);
                xrtValueRelease(result);
                result = NULL;
            }
        }
    } else if (!xrtGetError()) {
        redisError(XERR_VALUE, "RESP reply is incomplete");
    }
    closeFrame(&f);
    return result ? result : xrtValueNull();
}

xvalue* xl6RedisDecode(xstrview input)
{
    return xl6RedisDecodeBytes((xbytesview){(cbytes)input.Data, input.Size});
}

xvalue* xl6RedisDecodeBuffer(void* data, size_t size)
{
    return xl6RedisDecodeBytes((xbytesview){data, size});
}

bool xl6RedisComplete(xstrview input)
{
    return isComplete((xbytesview){(cbytes)input.Data, input.Size});
}

bool xl6RedisCompleteBytes(xbytesview input)
{
    return isComplete(input);
}

bool xl6RedisCompleteBuffer(void* data, size_t size)
{
    return isComplete((xbytesview){data, size});
}

void* xl6RedisNewFrame(void)
{
    xrtClearError();
    redisFrame* f = xrtCalloc(1u, sizeof(*f));
    if (!f) return NULL;
    if (openFrame(f, true)) return f;
    xrtFree(f);
    return NULL;
}

bool xl6RedisFeedFrame(void* handle, void* data, size_t size)
{
    redisFrame* f = handle;
    xrtClearError();
    if (!feedFrame(f, (xbytesview){data, size})) return false;
    if (f->used == size) return true;
    redisError(XERR_VALUE, "redis: unexpected extra reply");
    return false;
}

xvalue* xl6RedisTakeFrame(void* handle)
{
    redisFrame* f = handle;
    xvalue* result = f->root;
    f->root = NULL;
    return result;
}

void xl6RedisFreeFrame(void* handle)
{
    if (!handle) return;
    closeFrame(handle);
    xrtFree(handle);
}
