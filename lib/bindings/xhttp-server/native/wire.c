#include "xlang_http_wire.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_runtime_export.h>
#include <__xl_runtime/xl6_net_bytes_abi.h>
#include <__xl_runtime/xl6_array_erased.h>
#include <stdlib.h>
#include <string.h>

/* This slot publishes one retained reference. Only operations supported
 * by XRT from any thread are exposed outside the connection Worker. */
struct XL6HttpConnectionSlot {
    xatomicptr Connection;
};

int xl6HttpConnectionSlotOpen(XL6HttpConnectionSlot** output)
{
    XL6HttpConnectionSlot* slot = xrtMalloc(sizeof(*slot));
    if (slot) xrtAtomicPtrInit(&slot->Connection, NULL);
    *output = slot;
    return slot ? 0 : -1;
}

void xl6HttpConnectionSlotDrop(XL6HttpConnectionSlot* slot)
{
    if (!slot) return;
    xrtHttpConnDestroy(xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE));
    xrtFree(slot);
}

static bool destroyConnectionSlot(void* raw)
{
    xl6HttpConnectionSlotDrop(raw);
    return true;
}

/* Only connections published by a live callback can be captured here.
 * XRT holds its own reference until its Worker has released the response
 * queue, exchange, transport and protocol adapter on close or upgrade.
 * Releasing the observation reference never runs user callbacks. */
const XL6_ForeignViewDescriptorV1 xl6HttpConnectionSlotPolicy = {
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF,
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.connection-slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyConnectionSlot
};

/* HTTP owns the listeners and the callback data. A network observer owns
 * just one XRT reference. Dropping it never requests shutdown or invokes
 * application callbacks, even after the engine has stopped. */
static bool destroyNetworkRef(void* raw)
{
    xrtNetServerDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpNetworkRefPolicy = {
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF,
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.network-ref", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyNetworkRef
};

static bool destroyConnectionRef(void* raw)
{
    xrtHttpConnDestroy(raw);
    return true;
}

/* Same thread-neutral release contract as the slot. No request, borrowed
 * transport or Worker-only operation is reachable from a retained view. */
const XL6_ForeignViewDescriptorV1 xl6HttpConnectionRefPolicy = {
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF,
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.connection-ref", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyConnectionRef
};

int xl6HttpSlotRetain(const XL6HttpConnectionSlot* slot, xhttpconn** output)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    if (connection) return xl6HttpConnectionRetain(connection, output);
    *output = NULL;
    xrtSetErrorKind(XERR_STATE);
    return -1;
}

bool xl6HttpConnectionCapture(xhttpconn* connection, XL6HttpConnectionSlot* slot)
{
    if (!xrtHttpConnRef(connection)) return false;
    void* empty = NULL;
    if (xrtAtomicPtrCompareExchange(&slot->Connection, &empty, connection, XMEMORY_ACQ_REL, XMEMORY_ACQUIRE))
        return true;
    xrtHttpConnDestroy(connection);
    return false;
}

/* The foreign call pins the slot. Publication is one-way and the reference
 * stays in place until slot destruction. None of these calls lend a pointer
 * or grant the caller access to the Worker's request/response state. */
void xl6HttpSlotStatus(const XL6HttpConnectionSlot* slot, XL6HttpConnectionStatus* output)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    *output = (XL6HttpConnectionStatus){0};
    if (!connection) return;
    /* Endpoint and transport are fixed at publication. Only state changes. */
    output->Endpoint = xrtHttpConnEndpoint(connection);
    output->Secure = xrtHttpConnSecure(connection);
    output->State = (unsigned)xrtHttpConnState(connection);
    output->Present = true;
}

bool xl6HttpSlotPaused(const XL6HttpConnectionSlot* slot)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    return connection && xrtHttpConnRequestBodyPaused(connection);
}

bool xl6HttpSlotResume(const XL6HttpConnectionSlot* slot)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    return connection && xrtHttpConnResumeRequestBody(connection);
}

bool xl6HttpSlotCloseConnection(const XL6HttpConnectionSlot* slot)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    return connection && xrtHttpConnClose(connection);
}

bool xl6HttpSlotAbortConnection(const XL6HttpConnectionSlot* slot)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    return connection && xrtHttpConnAbort(connection);
}

bool xl6HttpConnectionVisit(const XL6HttpConnectionSlot* slot, XL6HttpVisitConnection visit, void* data)
{
    xhttpconn* connection = xrtAtomicPtrLoad(&slot->Connection, XMEMORY_ACQUIRE);
    if (!connection || !xrtHttpConnRef(connection)) return false;
    bool ok = visit(connection, data);
    xerror* error = xrtTakeError();
    xrtHttpConnDestroy(connection);
    if (error) xrtSetErrorTake(error);
    return ok;
}

static void undoRefs(xnetref* refs, size_t count)
{
    xerror* error = xrtTakeError();
    while (count) {
        xnetref ref = refs[--count];
        ref.Release(ref.Context, ref.Data, ref.Size);
    }
    if (error) xrtSetErrorTake(error);
}

/* The native copy is complete before returning. Never keep the borrowed
 * pointer or a package callback in the asynchronous send queue. */
int xl6HttpRawNet(xhttpconn* connection, xvalue* wire, uint32 flags, int64 size, int64 offset)
{
    xvalue* handle = xrtValueObjectGet(wire, XRT_STR_LITERAL("handle"));
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetBytesHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_READ_SPAN_V1, &access)) return XNET_RESULT_ERROR;
    xbytesview view = xrtNetBytesView(access.raw);
    xnetresult result = XNET_RESULT_ERROR;
    if (offset < 0 || (uint64)offset > view.Size || size < -1) {
        xrtSetErrorKind(XERR_RANGE);
    } else {
        /* Use the same end clipping as NetBytes.toBytes(size, offset). */
        if (offset) view.Data += (size_t)offset;
        view.Size -= (size_t)offset;
        if (size >= 0 && (uint64)size < view.Size) view.Size = (size_t)size;
        result = xl6HttpRawCopy(connection, view, flags);
    }
    xerror* error = xrtTakeError();
    (void)xl6NativeHandleAccessEndV1(&access);
    if (error) xrtSetErrorTake(error);
    return result;
}

int xl6HttpRawRef(xhttpconn* connection, xvalue* value, uint32 flags)
{
    xnetref ref;
    if (!xl6NetRefFromBytesV1(value, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtHttpConnRespondRawRef(connection, &ref, flags);
    if (result != XNET_RESULT_OK) undoRefs(&ref, 1);
    return result;
}

/* The runtime owns the release callback and retains the entire immutable
 * value. Restrict only the view sent to XRT, never the owner's lifetime. */
static bool bytesRangeRef(xvalue* value, int64 offset, int64 size, xnetref* ref)
{
    if (!xl6NetRefFromBytesV1(value, ref)) return false;
    if (offset < 0 || (uint64)offset > ref->Size ||
            size <= 0 || (uint64)size > ref->Size - (size_t)offset) {
        xrtSetErrorKind(XERR_RANGE);
        undoRefs(ref, 1);
        return false;
    }
    ref->Data += (size_t)offset;
    ref->Size = (size_t)size;
    return true;
}

int xl6HttpRawRange(xhttpconn* connection, xvalue* wire, int64 offset, int64 size, uint32 flags)
{
    xnetref ref;
    if (!bytesRangeRef(wire, offset, size, &ref)) return XNET_RESULT_ERROR;
    xnetresult result = xrtHttpConnRespondRawRef(connection, &ref, flags);
    if (result != XNET_RESULT_OK) undoRefs(&ref, 1);
    return result;
}

int xl6HttpRawParts(xhttpconn* connection, xvalue* head, xvalue* body,
    int64 offset, int64 size, uint32 flags)
{
    xnetref refs[2];
    if (!xl6NetRefFromBytesV1(head, refs)) return XNET_RESULT_ERROR;
    if (!bytesRangeRef(body, offset, size, refs + 1)) {
        undoRefs(refs, 1);
        return XNET_RESULT_ERROR;
    }
    xnetresult result = xrtHttpConnRespondRawRefs(connection, refs, 2, flags);
    if (result != XNET_RESULT_OK) undoRefs(refs, 2);
    return result;
}

/* Each projected element owns its bytes independently of the input array.
 * The native operation either takes every reference or takes none. */
int xl6HttpRawRefs(xhttpconn* connection, const xvalue* array, uint32 flags)
{
    int64 count = xl6ArrayErasedSizeV1(array);
    if (count <= 0 || (uint64)count > SIZE_MAX / sizeof(xnetref)) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_RANGE);
        return XNET_RESULT_ERROR;
    }
    enum { INLINE_REFS = 8 };
    xnetref local[INLINE_REFS], *refs = local;
    size_t captured = 0;
    xnetresult result = XNET_RESULT_ERROR;
    for (int64 i = 0; i < count; i++) {
        xvalue* item = xl6ArrayErasedReadV1(array, i);
        if (!item) goto finish;
        xbytesview view;
        bool ok = xrtValueGetBytes(item, &view);
        if (ok && view.Size) {
            /* Empty segments need no descriptor. Allocate only on the
             * first overflow, leaving room for this item and the tail. */
            if (refs == local && captured == INLINE_REFS) {
                size_t capacity = captured + (size_t)(count - i);
                xnetref* more = xrtMalloc(capacity * sizeof(*more));
                if (!more) {
                    xrtValueRelease(item);
                    goto finish;
                }
                memcpy(more, local, sizeof(local));
                refs = more;
            }
            ok = xl6NetRefFromBytesV1(item, &refs[captured]);
            if (ok) ++captured;
        }
        xrtValueRelease(item);
        if (!ok) goto finish;
    }
    result = xrtHttpConnRespondRawRefs(connection, refs, captured, flags);
finish:
    if (result != XNET_RESULT_OK) undoRefs(refs, captured);
    if (refs != local) xrtFree(refs);
    return result;
}

int xl6HttpRawTake(xhttpconn* connection, xvalue* value, uint32 flags)
{
    xvalue* handle = xrtValueObjectGet(value, XRT_STR_LITERAL("handle"));
    XL6_NativeHandleAccessV1 access = {0};
    if (!xl6NativeHandleAccessBeginV1(handle, xl6BufferHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_WRITE_SPAN_V1, &access)) return XNET_RESULT_ERROR;
    xrtownershipscope mutation = {0};
    xnetresult result = XNET_RESULT_ERROR;
    if (xrtOwnershipMutationBegin(&mutation)) {
        xbuffer* buffer = access.raw;
        result = xrtHttpConnRespondRawTake(connection, buffer->Data, buffer->Size, flags);
        if (result == XNET_RESULT_OK) *buffer = (xbuffer){0};
        if (!xrtOwnershipScopeEnd(&mutation)) abort();
    }
    xerror* error = xrtTakeError();
    (void)xl6NativeHandleAccessEndV1(&access);
    if (error) xrtSetErrorTake(error);
    return result;
}
