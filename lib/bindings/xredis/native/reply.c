#include "xlang_xredis_reply.h"

int xl6RedisReplyReaderCreate(const xredisreplyreaderconfig* config, XL6RedisReplyReader** result)
{
    *result = NULL;
    XL6RedisReplyReader* reader = xrtMalloc(sizeof(*reader));
    if (!reader) return -1;
    if (!xredisReplyReaderCreate(config, &reader->Native)) {
        xerror* failure = xrtTakeError();
        xrtFree(reader);
        xrtSetErrorTake(failure);
        return -1;
    }
    reader->Status = XREDIS_REPLY_MORE;
    reader->Consumed = 0;
    *result = reader;
    return 0;
}

void xl6RedisReplyReaderDestroy(XL6RedisReplyReader* reader)
{
    if (!reader) return;
    xredisReplyReaderDestroy(reader->Native);
    xrtFree(reader);
}

static bool destroyReplyReader(void* reader)
{
    xl6RedisReplyReaderDestroy(reader);
    return true;
}

static bool releaseReply(void* reply)
{
    xredisReplyRelease(reply);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RedisReplyReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xredis.reply.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyReplyReader
};

const XL6_ForeignViewDescriptorV1 xl6RedisReplyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xredis.reply",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = releaseReply,
    /* Immutable XRT storage with atomic strong references, no callback edges. */
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
