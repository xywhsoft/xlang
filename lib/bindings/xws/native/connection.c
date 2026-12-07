#include "xlang_xws_connection.h"

static bool destroyConnection(void* raw)
{
    xrtWsConnDestroy(raw);
    return true;
}

static bool destroyFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

void xl6XwsDropUnpublished(xwsconn* connection)
{
    if (!connection) return;
    xerror* primary = xrtTakeError();
    (void)xrtWsConnAbort(connection);
    xrtWsConnDestroy(connection);
    xrtSetErrorTake(primary);
}

struct XL6XwsWriter {
    xwswriter* native;
};

static void dropWriter(XL6XwsWriter* writer)
{
    xwswriter* native = writer->native;
    if (!native) return;
    writer->native = NULL;
    xerror* primary = xrtTakeError();
    xrtWsWriterDestroy(native);
    if (primary) xrtSetErrorTake(primary);
}

static bool writeMessage(xwswriter* native, XL6XwsWriteMessage write, ptr context)
{
    if (!native) return false;
    XL6XwsWriter writer = {native};
    write(context, &writer);
    dropWriter(&writer);
    return true;
}

bool xl6XwsWithWriter(xwsconn* connection, uint8 opcode, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBegin(connection, opcode), write, context);
}

bool xl6XwsWithCompressedWriter(xwsconn* connection, uint8 opcode, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBeginCompressed(connection, opcode), write, context);
}

bool xl6XwsWriterFinished(const XL6XwsWriter* writer)
{
    return !writer->native;
}

int xl6XwsWriterWrite(XL6XwsWriter* writer, xbytesview part)
{
    if (writer->native) return xrtWsWriterWrite(writer->native, part);
    xrtSetErrorKind(XERR_STATE);
    return XNET_RESULT_ERROR;
}

int xl6XwsWriterFinish(XL6XwsWriter* writer, xbytesview part)
{
    if (!writer->native) {
        xrtSetErrorKind(XERR_STATE);
        return XNET_RESULT_ERROR;
    }
    int result = xrtWsWriterFinish(writer->native, part);
    /* The next Begin can reuse the same native storage. */
    if (result == XNET_RESULT_OK) dropWriter(writer);
    return result;
}

const XL6_ForeignViewDescriptorV1 xl6XwsConnectionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.connection", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyConnection
};

const XL6_ForeignViewDescriptorV1 xl6XwsFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFuture
};
