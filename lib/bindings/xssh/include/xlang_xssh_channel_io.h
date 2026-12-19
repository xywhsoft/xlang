#ifndef XLANG_XSSH_CHANNEL_IO_H
#define XLANG_XSSH_CHANNEL_IO_H

#include "xlang_xssh_messages.h"
#include "xlang_xssh_channel_core.h"
#include <__xl_runtime/xl6_foreign_view.h>

typedef struct XL6SshBlock XL6SshBlock;
typedef struct XL6SshPool XL6SshPool;
typedef struct XL6SshIo XL6SshIo;
typedef bool* XL6SshIoScope;
typedef bool (*XL6SshInspect)(const xnetbuf*, void*);

extern const XL6_ForeignViewDescriptorV1 xl6SshBlockPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SshChainPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SshPoolPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6SshIoPolicy;

int xl6SshBlockCopy(const void* data, size_t length, XL6SshBlock** output);
void xl6SshBlockDrop(XL6SshBlock* block);
size_t xl6SshBlockSize(const XL6SshBlock* block);
bool xl6SshBlockTaken(const XL6SshBlock* block);

int xl6SshChainOpen(xnetbuf** output);
void xl6SshChainDrop(xnetbuf* chain);
int xl6SshPoolOpen(XL6SshPool** output);
xnetbufpool* xl6SshPoolAcquire(XL6SshPool* pool);
void xl6SshPoolDrop(XL6SshPool* pool);
size_t xl6SshPoolLive(const XL6SshPool* pool);

int xl6SshIoOpen(const xsshchannelcore* channel, const xsshchannelioconfig* config,
                 XL6SshPool* pool, XL6SshIo** output);
void xl6SshIoDrop(XL6SshIo* io);
int xl6SshIoClear(XL6SshIo* io, xsshchannelcore* result);
int xl6SshIoSnapshot(const XL6SshIo* io, xsshchannelcore* result);
uint32 xl6SshIoPending(const XL6SshIo* io);
size_t xl6SshIoPendingBytes(const XL6SshIo* io);
size_t xl6SshIoReadable(const XL6SshIo* io, uint32 stream);
bool xl6SshIoReadBuffer(const XL6SshIo* io, uint32 stream, XL6SshInspect inspect, void* context);
int xl6SshIoRead(XL6SshIo* io, uint32 stream, void* data, size_t capacity, size_t* count);
int xl6SshIoConsume(XL6SshIo* io, uint32 stream, size_t size);
size_t xl6SshIoQueued(const XL6SshIo* io, uint32 stream);
size_t xl6SshIoWritable(const XL6SshIo* io);
size_t xl6SshIoSendLimit(const XL6SshIo* io, uint32 stream);

int xl6SshIoWrite(XL6SshIo* io, uint32 stream, const void* data, size_t size);
int xl6SshIoWriteBorrow(XL6SshIo* io, uint32 stream, XL6SshBlock* block);
int xl6SshIoWriteTake(XL6SshIo* io, uint32 stream, XL6SshBlock* block);
int xl6SshIoWriteRef(XL6SshIo* io, uint32 stream, XL6SshBlock* block);
int xl6SshIoWriteBuffer(XL6SshIo* io, uint32 stream, xnetbuf* chain);

int xl6SshIoReceivePrepare(XL6SshIo* io, uint32 stream, uint32 recipient, const void* data, size_t length,
                           const XL6SshRange* range);
int xl6SshIoReceiveCommit(XL6SshIo* io);
int xl6SshIoReceiveAbort(XL6SshIo* io);
int xl6SshIoSendPrepare(XL6SshIo* io, uint32 stream, void* data, size_t capacity, size_t position,
                        XL6SshRange* payload, size_t* next);
int xl6SshIoSendCommit(XL6SshIo* io);
int xl6SshIoSendAbort(XL6SshIo* io);
int xl6SshIoConfirm(XL6SshIo* io, uint32 recipient, uint32 sender, uint32 window, uint32 maxPacket);
int xl6SshIoFail(XL6SshIo* io, uint32 recipient, uint32 reason);
int xl6SshIoAccept(XL6SshIo* io);
int xl6SshIoReject(XL6SshIo* io, uint32 reason);
int xl6SshIoAdjustReceive(XL6SshIo* io, uint32 recipient, uint32 amount);
int xl6SshIoAdjustSend(XL6SshIo* io, uint32 amount);
int xl6SshIoEofReceive(XL6SshIo* io, uint32 recipient);
int xl6SshIoEofSend(XL6SshIo* io);
int xl6SshIoCloseReceive(XL6SshIo* io, uint32 recipient);
int xl6SshIoCloseSend(XL6SshIo* io);

static inline int xl6SshIoDefaults(xsshchannelioconfig* config)
{
    xrtSshChannelIoConfigInit(config);
    return 0;
}

static inline int xl6SshIoCreate(const xsshchannelcore* channel, const xsshchannelioconfig* config, XL6SshIo** out)
{
    return xl6SshIoOpen(channel, config, NULL, out);
}

static inline int xl6SshIoReceiveAll(XL6SshIo* io, uint32 stream, uint32 recipient, const void* data, size_t length)
{
    return xl6SshIoReceivePrepare(io, stream, recipient, data, length, NULL);
}

#endif
