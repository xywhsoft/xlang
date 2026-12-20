#ifndef XLANG_XSSH_CLIENT_H
#define XLANG_XSSH_CLIENT_H

#include "xlang_xssh_stream.h"
#include "xlang_xssh_forward.h"

typedef struct XL6SshClient XL6SshClient;
typedef struct XL6SshClientEvent XL6SshClientEvent;
typedef void (*XL6SshClientHandler)(XL6SshClientEvent*, void*);

typedef struct XL6SshClientConfig {
    XL6SshClientCoreConfig Core;
    xsshchannelsconfig Channels;
    int64 ReadyTimeout;
    size_t ControlInitial;
    size_t ControlLimit;
    size_t GlobalReplyLimit;
} XL6SshClientConfig;

typedef struct XL6SshClientNotice {
    uint64 ReplyToken;
    uint32 Local, Reason;
    bool HasChannel, HasReplyToken, Incoming;
} XL6SshClientNotice;

typedef struct XL6SshClientWriter {
    xsshwriter* writer;
    const xsshchannelcore* channel;
    xsshcode code;
} XL6SshClientWriter;

typedef bool (*XL6SshClientBuild)(XL6SshClientWriter*, void*);

#define XL6_SSH_WAIT_BLOCK_SIZE 4
typedef struct XL6SshWaitSlot {
    uint64 id;
    xfuture* future;
} XL6SshWaitSlot;

typedef struct XL6SshWaitBlock {
    XL6SshWaitSlot slots[XL6_SSH_WAIT_BLOCK_SIZE];
    struct XL6SshWaitBlock* next;
} XL6SshWaitBlock;

struct XL6SshClient {
    XL6SshStream link;
    xsshclient value;
    XL6SshClientHandler handler;
    bool authenticating;
    bool retryAuth;
    bool building;
    xatomic32 waitLock;
    XL6SshWaitBlock waits;
};

struct XL6SshClientEvent {
    XL6SshClient* client;
    uint32 kind;
    int value;
    size_t queued;
    const xsshsessiontcppacket* packet;
    xsshsessionstreamdecision decision;
    XL6SshClientNotice notice;
};

void xl6SshClientConfigInit(bool* ok, XL6SshClientConfig* output);
bool xl6SshStreamAdoptDial(XL6SshStream* self, xnetstream* peer);
void xl6SshClientDialConfigInit(xnetdialconfig* output);
bool xl6SshClientDialConfigValid(const xnetdialconfig* options);
int xl6SshClientDial(xvalue* engine, xvalue* resolver, const XL6SshClientConfig* config, const xnetdialconfig* options,
    xstrview user, xstrview host, uint16 port, XL6SshClientHandler handler, void* data,
    const XL6SshStreamOwner* owner, xstrview version, XL6SshClient** output);
int xl6SshClientDialCancel(xvalue* engine, xvalue* resolver, const XL6SshClientConfig* config, const xnetdialconfig* options,
    xstrview user, xstrview host, uint16 port, XL6SshClientHandler handler, void* data,
    const XL6SshStreamOwner* owner, xvalue* token, xstrview version, XL6SshClient** output);
int xl6SshClientConnect(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output);
int xl6SshClientListenOnce(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output);
bool xl6SshClientAttach(XL6SshClient* self, xnetstream* peer);
uint16 xl6SshClientPort(XL6SshClient* self);
void xl6SshClientRelease(XL6SshClient* self);
void xl6SshClientWakeNotify(XL6SshClient* self);
void xl6SshClientDrop(XL6SshClient* self);
bool xl6SshClientStop(XL6SshClient* self);
bool xl6SshClientWake(XL6SshClient* self);
int xl6SshClientWait(XL6SshClient* self, int64 timeout);
bool xl6SshClientFinished(XL6SshClient* self);

uint32 xl6SshClientKind(XL6SshClientEvent* event);
int xl6SshClientValue(XL6SshClientEvent* event);
size_t xl6SshClientQueued(XL6SshClientEvent* event);
uint32 xl6SshClientState(XL6SshClientEvent* event);
bool xl6SshClientIsCurrent(XL6SshClientEvent* event);
uint32 xl6SshClientStream(XL6SshClientEvent* event);
uint32 xl6SshClientSession(XL6SshClientEvent* event);
uint32 xl6SshClientReader(XL6SshClientEvent* event);
size_t xl6SshClientChannels(XL6SshClientEvent* event);
size_t xl6SshClientGlobalReplies(XL6SshClientEvent* event);
int xl6SshClientGlobalReplyReserve(XL6SshClientEvent* event, size_t capacity);
int xl6SshClientHostKey(XL6SshClientEvent* event, void* output, size_t capacity, size_t* size);
int xl6SshClientHostKeyAccept(XL6SshClientEvent* event);
int xl6SshClientHostKeyReject(XL6SshClientEvent* event);
int xl6SshClientMethods(XL6SshClientEvent* event, void* output, size_t capacity, size_t* size, bool* partial);
int xl6SshClientPassword(XL6SshClientEvent* event, const void* password, size_t size);
int xl6SshClientIdentity(XL6SshClientEvent* event, const void* input, size_t length, const XL6SshEd25519IdentityView* view);
int xl6SshClientPacket(XL6SshClientEvent* event, void* output, size_t capacity, uint32* kind, size_t* size);
bool xl6SshClientDecide(XL6SshClientEvent* event, uint32 decision);
int xl6SshClientPacketAccept(XL6SshClientEvent* event);
int xl6SshClientPacketReject(XL6SshClientEvent* event);
int xl6SshClientPacketRetry(XL6SshClientEvent* event);
bool xl6SshClientAbort(XL6SshClientEvent* event);

void xl6SshClientNotice(XL6SshClientEvent* event, XL6SshClientNotice* result);
bool xl6SshClientOwnsChannel(XL6SshClientEvent* event, uint32 local);
void xl6SshClientLookup(XL6SshClientEvent* event, uint32 local, bool* found, XL6SshChannelInfo* snapshot);
int xl6SshClientReserve(XL6SshClientEvent* event, uint32 local, size_t capacity);
size_t xl6SshClientWriterSpace(XL6SshClientWriter* target);
bool xl6SshClientWriterByte(XL6SshClientWriter* target, uint8 value);
bool xl6SshClientWriterU32(XL6SshClientWriter* target, uint32 value);
bool xl6SshClientWriterString(XL6SshClientWriter* target, xbytesview value);
bool xl6SshClientWriterBytes(XL6SshClientWriter* target, xbytesview value);
bool xl6SshClientWriterOpen(XL6SshClientWriter* target, xstrview type, xbytesview fields);
int xl6SshClientSend(XL6SshClientEvent* event, xbytesview payload, int64 local, bool channelReply, uint64 token);
int xl6SshClientBuild(XL6SshClientEvent* event, XL6SshClientBuild write, void* data, int64 local, bool channelReply, uint64 token);
int xl6SshClientChannelOpen(XL6SshClientEvent* event, XL6SshClientBuild write, void* data, uint32* local);
int xl6SshClientChannelAccept(XL6SshClientEvent* event, uint32* local);
int xl6SshClientChannelReject(XL6SshClientEvent* event, uint32 reason);
int xl6SshClientMeasure(XL6SshClientBuild write, void* data, size_t limit, size_t* size);
int xl6SshClientMeasureOpen(const xsshchannelcore* channel, XL6SshClientBuild write, void* data, size_t limit, size_t* size);
size_t xl6SshClientReadable(XL6SshClientEvent* event, uint32 local, uint32 stream);
int xl6SshClientRead(XL6SshClientEvent* event, uint32 local, void* output, size_t capacity, uint32 stream, size_t* read);
int xl6SshClientWrite(XL6SshClientEvent* event, uint32 local, xbytesview payload, uint32 stream);
size_t xl6SshClientPending(XL6SshClientEvent* event, uint32 local, uint32 stream);
int xl6SshClientChannelFlush(XL6SshClientEvent* event, uint32 local, uint32 stream);
int xl6SshClientChannelAdjust(XL6SshClientEvent* event, uint32 local);
int xl6SshClientChannelEof(XL6SshClientEvent* event, uint32 local);
int xl6SshClientChannelClose(XL6SshClientEvent* event, uint32 local);

int xl6SshClientSessionOpen(XL6SshClientEvent* event, uint32* local);
int xl6SshClientSessionRequest(XL6SshClientEvent* event, uint32 local, xstrview name, xbytesview fields, bool wantReply, uint64 token);
int xl6SshClientSessionEnv(XL6SshClientEvent* event, uint32 local, xbytesview name, xbytesview value, bool wantReply, uint64 token);
int xl6SshClientSessionShell(XL6SshClientEvent* event, uint32 local, bool wantReply, uint64 token);
int xl6SshClientSessionExec(XL6SshClientEvent* event, uint32 local, xbytesview command, bool wantReply, uint64 token);
int xl6SshClientSessionSubsystem(XL6SshClientEvent* event, uint32 local, xbytesview subsystem, bool wantReply, uint64 token);
int xl6SshClientSessionSignal(XL6SshClientEvent* event, uint32 local, xstrview name);
int xl6SshClientSessionBreak(XL6SshClientEvent* event, uint32 local, uint32 lengthMs, bool wantReply, uint64 token);
int xl6SshClientSessionPty(XL6SshClientEvent* event, uint32 local, xbytesview terminal, uint32 columns, uint32 rows, uint32 width, uint32 height, xbytesview modes, bool wantReply, uint64 token);
int xl6SshClientSessionResize(XL6SshClientEvent* event, uint32 local, uint32 columns, uint32 rows, uint32 width, uint32 height);
int xl6SshClientDirectTcpipOpen(XL6SshClientEvent* event, xbytesview host, uint32 port, xbytesview originator, uint32 originPort, uint32* local);
int xl6SshClientForwardedTcpipAccept(XL6SshClientEvent* event, uint32* local, XL6SshTcpipOpen* result);
int xl6SshClientTcpipForward(XL6SshClientEvent* event, xbytesview address, uint32 port, uint64 token);
int xl6SshClientTcpipForwardCancel(XL6SshClientEvent* event, xbytesview address, uint32 port, uint64 token);

extern const XL6_ForeignViewDescriptorV1 xl6SshClientFuturePolicy;
void xl6SshClientFutureDrop(xfuture* future);
int xl6SshClientFutureState(xfuture* future);
int xl6SshClientFutureWait(xfuture* future, int64 timeout);
bool xl6SshClientFutureCancel(xfuture* future);
bool xl6SshClientFutureError(xfuture* future);
bool xl6SshClientTraceWaits(const XL6SshClient* self, xrtownershipvisitor visit, void* context);
void xl6SshClientDropWaits(XL6SshClient* self);
int xl6SshClientTakeFuture(XL6SshClient* self, uint64 id, xfuture** output);
bool xl6SshClientDiscardWait(XL6SshClientEvent* event, uint64 id);
uint64 xl6SshClientWaitAsync(XL6SshClientEvent* event, uint32 condition);
uint64 xl6SshClientGlobalReplyAsync(XL6SshClientEvent* event, uint64 token);
uint64 xl6SshClientChannelWaitAsync(XL6SshClientEvent* event, uint32 local, uint32 condition);
uint64 xl6SshClientChannelReadAsync(XL6SshClientEvent* event, uint32 local, uint32 stream);
uint64 xl6SshClientChannelReplyAsync(XL6SshClientEvent* event, uint32 local, uint64 token);

#endif