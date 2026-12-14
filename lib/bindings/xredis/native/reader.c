#include "xlang_xredis_reader.h"

/* XRT retains Callback/User. The foreign root holds one traced reference for
 * the reader's entire lifetime. No new native reference is needed per event
 * because an active callback cannot close this reader. */
static xredisreadaction deliverEvent(const xredisreadevent* event, void* context)
{
    XL6RedisReader* reader = context;
    return (xredisreadaction)reader->Callback(event, reader->User);
}

int xl6RedisReaderCreate(const xredisreaderconfig* config, XL6RedisReadProc callback, void* user,
                         const XL6RedisReadOwner* owner, XL6RedisReader** result)
{
    *result = NULL;
    if (!callback || !owner || !owner->Hold || !owner->Drop) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_READER_ARGUMENT, "missing read callback");
        return -1;
    }
    XL6RedisReader* reader = xrtCalloc(1, sizeof(*reader));
    if (!reader) return -1;
    if (!xredisReaderCreate(config, deliverEvent, reader, &reader->Native) ||
        !owner->Hold(owner->reference.Data)) {
        xerror* failure = xrtTakeError();
        xredisReaderDestroy(reader->Native);
        xrtFree(reader);
        xrtSetErrorTake(failure);
        return -1;
    }
    reader->Callback = callback;
    reader->User = user;
    reader->Owner = *owner;
    *result = reader;
    return 0;
}

static bool idle(void* raw)
{
    const XL6RedisReader* reader = raw;
    if (!reader->Active) return true;
    xrtSetErrorInfo(XERR_STATE, "xrt.redis", XREDIS_READER_STATE, "reader callback cannot reenter mutation");
    return false;
}

int xl6RedisReaderFeed(XL6RedisReader* reader, xbytesview input, size_t offset)
{
    if (!idle(reader)) return XREDIS_READER_ERROR;
    if (offset > input.Size) {
        xrtSetErrorInfo(XERR_ARGUMENT, "xrt.redis", XREDIS_READER_ARGUMENT, "reader offset exceeds input");
        return XREDIS_READER_ERROR;
    }
    if (offset) {
        input.Data += offset;
        input.Size -= offset;
    }
    reader->Active = true;
    xredisreadstatus status = xredisReaderFeed(reader->Native, input, &reader->Consumed);
    reader->Active = false;
    return status;
}

static bool destroyReader(void* raw)
{
    XL6RedisReader* reader = raw;
    if (!reader) return true;
    if (!xredisReaderDestroy(reader->Native)) return false;
    xerror* primary = xrtTakeError();
    (void)reader->Owner.Drop(reader->Owner.reference.Data);
    xrtFree(reader);
    if (primary) xrtSetErrorTake(primary);
    return true;
}

void xl6RedisReaderDestroy(XL6RedisReader* reader)
{
    (void)destroyReader(reader);
}

static bool traceReader(const void* raw, XL6_ModuleOwnershipVisit visit, void* user)
{
    const XL6RedisReader* reader = raw;
    return visit(reader->Owner.reference, user);
}

const XL6_ForeignViewDescriptorV1 xl6RedisReaderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xredis.reader",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyReader,
    .TraceRaw = traceReader,
    .RequestClose = idle
};
