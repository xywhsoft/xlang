#ifndef XLANG_XREDIS_REPLY_H
#define XLANG_XREDIS_REPLY_H

#include "xlang_xredis.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* The compiler publishes owned results transactionally. Keep feed progress
 * with the reader so even a terminal error leaves Consumed observable. */
typedef struct XL6RedisReplyReader {
    xredisreplyreader* Native;
    int Status;
    size_t Consumed;
} XL6RedisReplyReader;

/* No borrowed pointer can escape a Reply. The bytes form a separate output. */
typedef struct XL6RedisReplyValue {
    xredisreplytype Type;
    uint32 Flags;
    uint64 Length;
    int64 Integer;
    bool Boolean;
    size_t ChildCount;
    size_t FirstChild;
    size_t Next;
    size_t Attributes;
} XL6RedisReplyValue;

extern const XL6_ForeignViewDescriptorV1 xl6RedisReplyReaderPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RedisReplyPolicy;

int xl6RedisReplyReaderCreate(const xredisreplyreaderconfig* config, XL6RedisReplyReader** result);
void xl6RedisReplyReaderDestroy(XL6RedisReplyReader* reader);

static inline int xl6RedisReplyReaderConfigInit(xredisreplyreaderconfig* config)
{
    return xredisReplyReaderConfigInit(config);
}

static inline int xl6RedisReplyReaderInfo(const XL6RedisReplyReader* reader, xredisreplyreaderinfo* info)
{
    return xredisReplyReaderInfo(reader->Native, info);
}

static inline bool xl6RedisReplyReaderReset(XL6RedisReplyReader* reader)
{
    if (!xredisReplyReaderReset(reader->Native)) return false;
    reader->Status = XREDIS_REPLY_MORE;
    reader->Consumed = 0;
    return true;
}

static inline bool xl6RedisReplyReaderFinish(XL6RedisReplyReader* reader)
{
    return xredisReplyReaderFinish(reader->Native);
}

static inline int xl6RedisReplyReaderFeed(XL6RedisReplyReader* reader, xbytesview input,
                                         size_t offset, xredisreply** result)
{
    *result = NULL;
    if (offset > input.Size) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_REPLY_ARGUMENT, "reply offset exceeds input");
        return -1;
    }
    if (offset) {
        input.Data += offset;
        input.Size -= offset;
    }
    reader->Status = xredisReplyReaderFeed(reader->Native, input, &reader->Consumed, result);
    return reader->Status == XREDIS_REPLY_ERROR ? -1 : 0;
}

static inline int xl6RedisReplyRetain(xredisreply* reply, xredisreply** result)
{
    *result = NULL;
    if (!xredisReplyRetain(reply)) return -1;
    *result = reply;
    return 0;
}

static inline int xl6RedisReplyInfo(const xredisreply* reply, xredisreplyinfo* info)
{
    return xredisReplyInfo(reply, info);
}

static inline int xl6RedisReplyGet(const xredisreply* reply, size_t index, XL6RedisReplyValue* value,
                                  xbytesview* bytesOut)
{
    xredisreplyvalue node;
    if (!xredisReplyGet(reply, index, &node)) return 0;
    *value = (XL6RedisReplyValue){node.Type, node.Flags, node.Length, node.Integer, node.Boolean,
        node.ChildCount, node.FirstChild, node.Next, node.Attributes};
    *bytesOut = node.Data;
    return 1;
}

static inline int xl6RedisReplyDouble(const xredisreply* reply, size_t index, double* value)
{
    return xredisReplyDouble(reply, index, value);
}

#endif
