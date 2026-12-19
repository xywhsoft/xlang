#include "xlang_xssh_channel_io.h"
#include <string.h>

struct XL6SshBlock {
    volatile int32 refs;
    void* data;
    size_t size;
    bool taken;
};

struct XL6SshPool {
    volatile int32 refs;
    xnetbufpool* pool;
};

/* xrtSshChannelIoWriteBorrow has no release callback. Each entry covers
 * the gap after the previous borrow and its own bytes, on this stream only. */
typedef struct SshBorrow {
    XL6SshBlock* block;
    size_t remaining;
    struct SshBorrow* next;
} SshBorrow;

typedef struct SshBorrows {
    SshBorrow* first;
    SshBorrow* last;
    size_t tracked;
    SshBorrow local;
} SshBorrows;

struct XL6SshIo {
    bool active;
    XL6SshPool* pool;
    xsshchannelcore channel;
    xsshchannelio io;
    SshBorrows borrows[2];
};

int xl6SshBlockCopy(const void* data, size_t length, XL6SshBlock** output)
{
    *output = NULL;
    XL6SshBlock* block = xrtCalloc(1, sizeof(*block));
    if (!block) return -1;
    if (length) {
        block->data = xrtMalloc(length);
        if (!block->data) {
            xrtFree(block);
            return -1;
        }
        memcpy(block->data, data, length);
    }
    block->refs = 1;
    block->size = length;
    *output = block;
    return 0;
}

void xl6SshBlockDrop(XL6SshBlock* block)
{
    if (!block || xrtRefRelease(&block->refs) != 0) return;
    if (block->data) xrtFree(block->data);
    xrtFree(block);
}

size_t xl6SshBlockSize(const XL6SshBlock* block) { return block->size; }
bool xl6SshBlockTaken(const XL6SshBlock* block) { return block->taken; }

int xl6SshChainOpen(xnetbuf** output)
{
    *output = xrtMalloc(sizeof(**output));
    if (!*output) return -1;
    if (xrtNetBufInit(*output, NULL)) return 0;
    xrtFree(*output);
    *output = NULL;
    return -1;
}

void xl6SshChainDrop(xnetbuf* chain)
{
    if (!chain) return;
    xrtNetBufClear(chain);
    xrtFree(chain);
}

int xl6SshPoolOpen(XL6SshPool** output)
{
    *output = NULL;
    XL6SshPool* owner = xrtMalloc(sizeof(*owner));
    if (!owner) return -1;
    owner->pool = xrtNetBufPoolCreate(NULL);
    if (!owner->pool) {
        xrtFree(owner);
        return -1;
    }
    owner->refs = 1;
    *output = owner;
    return 0;
}

xnetbufpool* xl6SshPoolAcquire(XL6SshPool* pool)
{
    return xrtRefRetain(&pool->refs) < 0 ? NULL : pool->pool;
}

void xl6SshPoolDrop(XL6SshPool* pool)
{
    if (!pool || xrtRefRelease(&pool->refs) != 0) return;
    xrtNetBufPoolDestroy(pool->pool);
    xrtFree(pool);
}

size_t xl6SshPoolLive(const XL6SshPool* pool)
{
    xnetbufpoolinfo info = {0};
    xrtNetBufPoolGet(pool->pool, &info);
    return info.LiveBlocks;
}

int xl6SshIoOpen(const xsshchannelcore* channel, const xsshchannelioconfig* config,
                 XL6SshPool* pool, XL6SshIo** output)
{
    *output = NULL;
    XL6SshIo* state = xrtCalloc(1, sizeof(*state));
    if (!state) return -1;
    state->channel = *channel;
    xnetbufpool* native = pool ? xl6SshPoolAcquire(pool) : NULL;
    if (pool && !native) {
        xrtFree(state);
        return -1;
    }
    state->pool = pool;
    if (!xrtSshChannelIoInit(&state->io, native, &state->channel, config)) {
        xl6SshPoolDrop(pool);
        xrtFree(state);
        return -1;
    }
    *output = state;
    return 0;
}

/* Reuse one node per stream. It can become free before later borrows
 * finish. The next append then links it at the tail like any other node. */
static void freeBorrow(SshBorrows* list, SshBorrow* entry)
{
    if (entry == &list->local) entry->block = NULL;
    else xrtFree(entry);
}

static void consumeBorrows(SshBorrows* list, size_t count)
{
    if (count > list->tracked) count = list->tracked;
    list->tracked -= count;
    while (count && list->first) {
        SshBorrow* entry = list->first;
        if (count < entry->remaining) {
            entry->remaining -= count;
            break;
        }
        count -= entry->remaining;
        list->first = entry->next;
        if (!list->first) list->last = NULL;
        xl6SshBlockDrop(entry->block);
        freeBorrow(list, entry);
    }
}

int xl6SshIoClear(XL6SshIo* state, xsshchannelcore* result)
{
    xrtSshChannelIoClear(&state->io);
    consumeBorrows(&state->borrows[0], SIZE_MAX);
    consumeBorrows(&state->borrows[1], SIZE_MAX);
    xl6SshPoolDrop(state->pool);
    state->pool = NULL;
    *result = state->channel;
    return 0;
}

void xl6SshIoDrop(XL6SshIo* state)
{
    if (!state) return;
    xsshchannelcore ignored;
    xl6SshIoClear(state, &ignored);
    xrtFree(state);
}

int xl6SshIoSnapshot(const XL6SshIo* state, xsshchannelcore* result)
{
    *result = state->channel;
    return 0;
}

uint32 xl6SshIoPending(const XL6SshIo* state) { return (uint32)state->io.Pending; }
size_t xl6SshIoPendingBytes(const XL6SshIo* state) { return state->io.PendingBytes; }

size_t xl6SshIoReadable(const XL6SshIo* state, uint32 stream)
{
    return xrtSshChannelIoReadable(&state->io, (xsshchanneliostream)stream);
}

bool xl6SshIoReadBuffer(const XL6SshIo* state, uint32 stream, XL6SshInspect inspect, void* context)
{
    const xnetbuf* buffer = xrtSshChannelIoReadBuffer(&state->io, (xsshchanneliostream)stream);
    return buffer && inspect && inspect(buffer, context);
}

int xl6SshIoRead(XL6SshIo* state, uint32 stream, void* data, size_t capacity, size_t* count)
{
    *count = 0;
    return xrtSshChannelIoRead(&state->io, (xsshchanneliostream)stream, data, capacity, count);
}

int xl6SshIoConsume(XL6SshIo* state, uint32 stream, size_t size)
{
    return xrtSshChannelIoConsume(&state->io, (xsshchanneliostream)stream, size);
}

size_t xl6SshIoQueued(const XL6SshIo* state, uint32 stream)
{
    return xrtSshChannelIoQueued(&state->io, (xsshchanneliostream)stream);
}

size_t xl6SshIoWritable(const XL6SshIo* state)
{
    return xrtSshChannelIoWritable(&state->io);
}

size_t xl6SshIoSendLimit(const XL6SshIo* state, uint32 stream)
{
    return xrtSshChannelIoSendLimit(&state->io, (xsshchanneliostream)stream);
}

int xl6SshIoWrite(XL6SshIo* state, uint32 stream, const void* data, size_t size)
{
    return xrtSshChannelIoWrite(&state->io, (xsshchanneliostream)stream, data, size);
}

int xl6SshIoWriteBorrow(XL6SshIo* state, uint32 stream, XL6SshBlock* block)
{
    if (stream > XSSH_CHANNEL_IO_STDERR || block->taken) return XSSH_ERROR_STATE;
    xsshchanneliostream kind = (xsshchanneliostream)stream;
    if (!block->size) return xrtSshChannelIoWriteBorrow(&state->io, kind, NULL, 0);
    SshBorrows* list = &state->borrows[stream];
    size_t queued = xrtSshChannelIoQueued(&state->io, kind);
    if (list->tracked > queued || !state->io.Initialized || state->io.Pending) return XSSH_ERROR_STATE;
    if (block->size > xrtSshChannelIoWritable(&state->io)) return XSSH_ERROR_SPACE;
    SshBorrow* entry = list->local.block ? xrtMalloc(sizeof(*entry)) : &list->local;
    if (!entry) return XSSH_ERROR_SPACE;
    if (xrtRefRetain(&block->refs) < 0) {
        freeBorrow(list, entry);
        return XSSH_ERROR_STATE;
    }
    int code = xrtSshChannelIoWriteBorrow(&state->io, kind, block->data, block->size);
    if (code != XSSH_OK) {
        xl6SshBlockDrop(block);
        freeBorrow(list, entry);
        return code;
    }
    size_t end = queued + block->size;
    *entry = (SshBorrow){block, end - list->tracked, NULL};
    if (list->last) list->last->next = entry;
    else list->first = entry;
    list->last = entry;
    list->tracked = end;
    return XSSH_OK;
}

int xl6SshIoWriteTake(XL6SshIo* state, uint32 stream, XL6SshBlock* block)
{
    if (block->taken) return XSSH_ERROR_STATE;
    /* Only the original thread may start another use. A previously queued
     * borrow or reference must finish before the allocation can be moved. */
    int32 count = xrtRefRetain(&block->refs);
    if (count < 0) return XSSH_ERROR_STATE;
    xrtRefRelease(&block->refs);
    if (count != 2) return XSSH_ERROR_STATE;
    int code = xrtSshChannelIoWriteTake(&state->io, (xsshchanneliostream)stream, block->data, block->size);
    if (code == XSSH_OK && block->size) {
        block->taken = true;
        block->data = NULL;
        block->size = 0;
    }
    return code;
}

static void releaseBlock(ptr context, cbytes data, size_t size)
{
    (void)data;
    (void)size;
    xl6SshBlockDrop(context);
}

int xl6SshIoWriteRef(XL6SshIo* state, uint32 stream, XL6SshBlock* block)
{
    if (block->taken || xrtRefRetain(&block->refs) < 0) return XSSH_ERROR_STATE;
    int code = xrtSshChannelIoWriteRef(&state->io, (xsshchanneliostream)stream,
                                      block->data, block->size, releaseBlock, block);
    if (code != XSSH_OK || !block->size) xl6SshBlockDrop(block);
    return code;
}

int xl6SshIoWriteBuffer(XL6SshIo* state, uint32 stream, xnetbuf* chain)
{
    return xrtSshChannelIoWriteBuffer(&state->io, (xsshchanneliostream)stream, chain);
}

int xl6SshIoReceivePrepare(XL6SshIo* state, uint32 stream, uint32 recipient, const void* data, size_t length,
                           const XL6SshRange* range)
{
    xbytesview payload;
    if (!xl6SshMessagePayload(data, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshChannelIoReceivePrepare(&state->io, (xsshchanneliostream)stream, recipient, payload);
}

/* The core is private. Only Prepare can produce the next snapshot, and
 * all other operations that change it reject an outstanding transaction. */
static bool beginCommit(XL6SshIo* state, xsshchanneliopending kind)
{
    if (state->io.Pending != kind) return false;
    memcpy(&state->channel, &state->io.ChannelAfter, sizeof(state->channel));
    return true;
}

static void restoreBefore(XL6SshIo* state)
{
    memcpy(&state->channel, &state->io.ChannelBefore, sizeof(state->channel));
}

int xl6SshIoReceiveCommit(XL6SshIo* state)
{
    if (!beginCommit(state, XSSH_CHANNEL_IO_PENDING_RECEIVE)) return XSSH_ERROR_STATE;
    int code = xrtSshChannelIoReceiveCommit(&state->io);
    if (code != XSSH_OK) restoreBefore(state);
    return code;
}

int xl6SshIoReceiveAbort(XL6SshIo* state)
{
    return xrtSshChannelIoReceiveAbort(&state->io);
}

int xl6SshIoSendPrepare(XL6SshIo* state, uint32 stream, void* data, size_t capacity, size_t position,
                        XL6SshRange* payload, size_t* next)
{
    xsshwriter writer = {data, capacity, position};
    xbytesview view;
    int code = xrtSshChannelIoSendPrepare(&state->io, (xsshchanneliostream)stream, &writer, &view);
    *next = writer.Size;
    *payload = code == XSSH_OK ? xl6SshMessageRange(data, view.Data, view.Size) : (XL6SshRange){0};
    return code;
}

int xl6SshIoSendCommit(XL6SshIo* state)
{
    if (!beginCommit(state, XSSH_CHANNEL_IO_PENDING_SEND)) return XSSH_ERROR_STATE;
    size_t count = state->io.PendingBytes;
    xsshchanneliostream stream = state->io.PendingStream;
    int code = xrtSshChannelIoSendCommit(&state->io);
    if (code == XSSH_OK) consumeBorrows(&state->borrows[stream], count);
    else restoreBefore(state);
    return code;
}

int xl6SshIoSendAbort(XL6SshIo* state)
{
    return xrtSshChannelIoSendAbort(&state->io);
}

static bool idleIo(const XL6SshIo* state)
{
    return state->io.Initialized && state->io.Pending == XSSH_CHANNEL_IO_PENDING_NONE;
}

int xl6SshIoConfirm(XL6SshIo* state, uint32 recipient, uint32 sender, uint32 window, uint32 maxPacket)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    xsshchannelconfirmation confirmation = {
        .Recipient = recipient, .Sender = sender, .Window = window, .MaxPacket = maxPacket
    };
    return xrtSshChannelCoreConfirmationCommit(&state->channel, &confirmation);
}

int xl6SshIoFail(XL6SshIo* state, uint32 recipient, uint32 reason)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    xsshchannelopenfailure failure = {.Recipient = recipient, .Reason = reason};
    return xrtSshChannelCoreFailureCommit(&state->channel, &failure);
}

int xl6SshIoAccept(XL6SshIo* state)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreAcceptCommit(&state->channel);
}

int xl6SshIoReject(XL6SshIo* state, uint32 reason)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreRejectCommit(&state->channel, reason);
}

int xl6SshIoAdjustReceive(XL6SshIo* state, uint32 recipient, uint32 amount)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    xsshchanneladjust adjust = {.Recipient = recipient, .Bytes = amount};
    return xrtSshChannelCoreAdjustReceiveCommit(&state->channel, &adjust);
}

int xl6SshIoAdjustSend(XL6SshIo* state, uint32 amount)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreAdjustSendCommit(&state->channel, amount);
}

int xl6SshIoEofReceive(XL6SshIo* state, uint32 recipient)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreEofReceiveCommit(&state->channel, recipient);
}

int xl6SshIoEofSend(XL6SshIo* state)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreEofSendCommit(&state->channel);
}

int xl6SshIoCloseReceive(XL6SshIo* state, uint32 recipient)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreCloseReceiveCommit(&state->channel, recipient);
}

int xl6SshIoCloseSend(XL6SshIo* state)
{
    if (!idleIo(state)) return XSSH_ERROR_STATE;
    return xrtSshChannelCoreCloseSendCommit(&state->channel);
}

static bool beginIo(void* raw, void* scope)
{
    XL6SshIo* state = raw;
    if (state->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    state->active = true;
    *(bool**)scope = &state->active;
    return true;
}

static bool endIo(void* scope)
{
    **(bool**)scope = false;
    return true;
}

static bool busyIo(const void* raw) { return ((const XL6SshIo*)raw)->active; }
static bool destroyIo(void* raw) { xl6SshIoDrop(raw); return true; }
static bool destroyBlock(void* raw) { xl6SshBlockDrop(raw); return true; }
static bool destroyChain(void* raw) { xl6SshChainDrop(raw); return true; }
static bool destroyPool(void* raw) { xl6SshPoolDrop(raw); return true; }

const XL6_ForeignViewDescriptorV1 xl6SshIoPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.channel_io", .watchAlignment = 1,
    .callBytes = sizeof(bool*), .callAlignment = _Alignof(bool*),
    .CallBegin = beginIo, .CallEnd = endIo, .Busy = busyIo,
    .Destroy = destroyIo, .DestroyUnadopted = destroyIo,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};

const XL6_ForeignViewDescriptorV1 xl6SshBlockPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.channel_block", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyBlock, .DestroyUnadopted = destroyBlock
};

const XL6_ForeignViewDescriptorV1 xl6SshChainPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.channel_chain", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyChain, .DestroyUnadopted = destroyChain
};

const XL6_ForeignViewDescriptorV1 xl6SshPoolPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.channel_pool", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyPool, .DestroyUnadopted = destroyPool
};
