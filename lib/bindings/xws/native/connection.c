#include "xlang_xws_frames.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_runtime_export.h>
#include <__xl_runtime/xl6_net_bytes_abi.h>
#include <stdlib.h>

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

bool xl6XwsWithTextWriter(xwsconn* connection, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBeginText(connection), write, context);
}

bool xl6XwsWithBinaryWriter(xwsconn* connection, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBeginBinary(connection), write, context);
}

bool xl6XwsWithTextCompressedWriter(xwsconn* connection, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBeginTextCompressed(connection), write, context);
}

bool xl6XwsWithBinaryCompressedWriter(xwsconn* connection, XL6XwsWriteMessage write, ptr context)
{
    return writeMessage(xrtWsConnBeginBinaryCompressed(connection), write, context);
}

bool xl6XwsWriterFinished(const XL6XwsWriter* writer)
{
    return !writer->native || xrtWsWriterIsFinished(writer->native);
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

typedef struct BufferTransfer {
    XL6_NativeHandleAccessV1 access;
    xrtownershipscope mutation;
} BufferTransfer;

static xbuffer* startBufferTransfer(xvalue* value, BufferTransfer* transfer)
{
    xvalue* handle = xrtValueObjectGet(value, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6BufferHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_WRITE_SPAN_V1, &transfer->access)) return NULL;
    if (xrtOwnershipMutationBegin(&transfer->mutation)) return transfer->access.raw;
    xerror* primary = xrtTakeError();
    (void)xl6NativeHandleAccessEndV1(&transfer->access);
    if (primary) xrtSetErrorTake(primary);
    return NULL;
}

static void completeBufferTransfer(BufferTransfer* transfer, xnetresult result)
{
    /* Like TcpStream.sendMove, publish and empty the source in one mutation. */
    if (result == XNET_RESULT_OK) *(xbuffer*)transfer->access.raw = (xbuffer){0};
    if (!xrtOwnershipScopeEnd(&transfer->mutation)) abort();
    xerror* primary = xrtTakeError();
    (void)xl6NativeHandleAccessEndV1(&transfer->access);
    if (primary) xrtSetErrorTake(primary);
}

static int sendBuffer(xwsconn* connection, uint8 opcode, xvalue* value, bool typed)
{
    BufferTransfer transfer = {0};
    xbuffer* buffer = startBufferTransfer(value, &transfer);
    if (!buffer) return XNET_RESULT_ERROR;
    xnetresult result;
    if (!typed) result = xrtWsConnSendTake(connection, opcode, buffer->Data, buffer->Size);
    else if (opcode == XWS_OPCODE_TEXT)
        result = xrtWsConnTextTake(connection, (char*)buffer->Data, buffer->Size);
    else result = xrtWsConnBinaryTake(connection, buffer->Data, buffer->Size);
    completeBufferTransfer(&transfer, result);
    return result;
}

int xl6XwsSendTake(xwsconn* connection, uint8 opcode, xvalue* value)
{
    return sendBuffer(connection, opcode, value, false);
}

int xl6XwsTextTake(xwsconn* connection, xvalue* value)
{
    return sendBuffer(connection, XWS_OPCODE_TEXT, value, true);
}

int xl6XwsBinaryTake(xwsconn* connection, xvalue* value)
{
    return sendBuffer(connection, XWS_OPCODE_BINARY, value, true);
}

int xl6XwsWriterWriteTake(XL6XwsWriter* writer, xvalue* value)
{
    if (!writer->native) {
        xrtSetErrorKind(XERR_STATE);
        return XNET_RESULT_ERROR;
    }
    BufferTransfer transfer = {0};
    xbuffer* buffer = startBufferTransfer(value, &transfer);
    if (!buffer) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsWriterWriteTake(writer->native, buffer->Data, buffer->Size);
    completeBufferTransfer(&transfer, result);
    return result;
}

int xl6XwsWriterFinishTake(XL6XwsWriter* writer, xvalue* value)
{
    if (!writer->native) {
        xrtSetErrorKind(XERR_STATE);
        return XNET_RESULT_ERROR;
    }
    BufferTransfer transfer = {0};
    xbuffer* buffer = startBufferTransfer(value, &transfer);
    if (!buffer) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsWriterFinishTake(writer->native, buffer->Data, buffer->Size);
    completeBufferTransfer(&transfer, result);
    if (result == XNET_RESULT_OK) dropWriter(writer);
    return result;
}

/* This handle owns only a Conn reference. The transport has its own
 * reference until it has cleared output and delivered Close on its Worker.
 * Dropping this reference never drives the protocol or user callbacks.
 * Worker-only methods are confined to the borrowed ConnectionView. */
const XL6_ForeignViewDescriptorV1 xl6XwsConnectionPolicy = {
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF,
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.connection", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyConnection
};

const XL6_ForeignViewDescriptorV1 xl6XwsFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFuture
};

/* Native acceptance is the transfer point. Do not inspect a transferred
 * reference, even before returning to xlang: Release may have run inline. */
int xl6XwsSendRefAsync(xwsconn* connection, uint8 opcode, xvalue* payload, xfuture** output)
{
    *output = NULL;
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return -1;
    *output = xrtWsConnSendRefAsync(connection, opcode, &ref);
    if (*output) return 0;
    ref.Release(ref.Context, ref.Data, ref.Size);
    return -1;
}

int xl6XwsTextRefAsync(xwsconn* connection, xvalue* payload, xfuture** output)
{
    *output = NULL;
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return -1;
    *output = xrtWsConnTextRefAsync(connection, &ref);
    if (*output) return 0;
    ref.Release(ref.Context, ref.Data, ref.Size);
    return -1;
}

int xl6XwsBinaryRefAsync(xwsconn* connection, xvalue* payload, xfuture** output)
{
    *output = NULL;
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return -1;
    *output = xrtWsConnBinaryRefAsync(connection, &ref);
    if (*output) return 0;
    ref.Release(ref.Context, ref.Data, ref.Size);
    return -1;
}

int xl6XwsSendRef(xwsconn* connection, uint8 opcode, xvalue* payload)
{
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsConnSendRef(connection, opcode, &ref);
    if (result != XNET_RESULT_OK) ref.Release(ref.Context, ref.Data, ref.Size);
    return result;
}

int xl6XwsTextRef(xwsconn* connection, xvalue* payload)
{
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsConnTextRef(connection, &ref);
    if (result != XNET_RESULT_OK) ref.Release(ref.Context, ref.Data, ref.Size);
    return result;
}

int xl6XwsBinaryRef(xwsconn* connection, xvalue* payload)
{
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsConnBinaryRef(connection, &ref);
    if (result != XNET_RESULT_OK) ref.Release(ref.Context, ref.Data, ref.Size);
    return result;
}

int xl6XwsWriterWriteRef(XL6XwsWriter* writer, xvalue* payload)
{
    if (!writer->native) {
        xrtSetErrorKind(XERR_STATE);
        return XNET_RESULT_ERROR;
    }
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsWriterWriteRef(writer->native, &ref);
    if (result != XNET_RESULT_OK) ref.Release(ref.Context, ref.Data, ref.Size);
    return result;
}

int xl6XwsWriterFinishRef(XL6XwsWriter* writer, xvalue* payload)
{
    if (!writer->native) {
        xrtSetErrorKind(XERR_STATE);
        return XNET_RESULT_ERROR;
    }
    xnetref ref;
    if (!xl6NetRefFromBytesV1(payload, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtWsWriterFinishRef(writer->native, &ref);
    if (result != XNET_RESULT_OK) ref.Release(ref.Context, ref.Data, ref.Size);
    else dropWriter(writer);
    return result;
}

/* Keep an immutable NetBytes handle live only until the native send has
 * consumed or copied the view. No release callback escapes the module. */
typedef struct NetPayload {
    XL6_NativeHandleAccessV1 access;
    xbytesview view;
} NetPayload;

static void endPayload(NetPayload* input)
{
    xerror* primary = xrtTakeError();
    (void)xl6NativeHandleAccessEndV1(&input->access);
    if (primary) xrtSetErrorTake(primary);
}

static bool beginPayload(NetPayload* input, xvalue* value, int64 size, int64 offset)
{
    xvalue* handle = xrtValueObjectGet(value, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetBytesHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_READ_SPAN_V1, &input->access)) return false;
    xbytesview view = xrtNetBytesView(input->access.raw);
    /* Match NetBytes.toBytes(size, offset), including clipping to the end. */
    if (size < -1 || offset < 0 || (uint64)offset > view.Size) {
        xrtSetErrorKind(XERR_RANGE);
        endPayload(input);
        return false;
    }
    if (offset) view.Data += (size_t)offset;
    view.Size -= (size_t)offset;
    if (size >= 0 && (uint64)size < view.Size) view.Size = (size_t)size;
    input->view = view;
    return true;
}

int xl6XwsSendNet(xwsconn* conn, uint8 opcode, xvalue* value, int64 size, int64 offset, bool compressed)
{
    NetPayload input = {0};
    if (!beginPayload(&input, value, size, offset)) return XNET_RESULT_ERROR;
    int result = compressed ? xrtWsConnSendCompressed(conn, opcode, input.view)
                            : xrtWsConnSend(conn, opcode, input.view);
    endPayload(&input);
    return result;
}

int xl6XwsSendNetAsync(xwsconn* conn, uint8 opcode, xvalue* value, int64 size, int64 offset,
                       bool compressed, xfuture** output)
{
    NetPayload input = {0};
    *output = NULL;
    if (!beginPayload(&input, value, size, offset)) return -1;
    *output = compressed ? xrtWsConnSendCompressedAsync(conn, opcode, input.view)
                         : xrtWsConnSendAsync(conn, opcode, input.view);
    endPayload(&input);
    return *output ? 0 : -1;
}

int xl6XwsWriterWriteNet(XL6XwsWriter* writer, xvalue* value, int64 size, int64 offset)
{
    NetPayload input = {0};
    if (!beginPayload(&input, value, size, offset)) return XNET_RESULT_ERROR;
    int result = xl6XwsWriterWrite(writer, input.view);
    endPayload(&input);
    return result;
}

int xl6XwsWriterFinishNet(XL6XwsWriter* writer, xvalue* value, int64 size, int64 offset)
{
    NetPayload input = {0};
    if (!beginPayload(&input, value, size, offset)) return XNET_RESULT_ERROR;
    int result = xl6XwsWriterFinish(writer, input.view);
    endPayload(&input);
    return result;
}
