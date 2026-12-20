#ifndef XLANG_XSSH_CLIENT_H
#define XLANG_XSSH_CLIENT_H

#include "xlang_xssh_stream.h"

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

struct XL6SshClient {
    XL6SshStream link;
    xsshclient value;
    XL6SshClientHandler handler;
    bool authenticating;
    bool retryAuth;
};

struct XL6SshClientEvent {
    XL6SshClient* client;
    uint32 kind;
    int value;
    size_t queued;
    const xsshsessiontcppacket* packet;
    xsshsessionstreamdecision decision;
    xsshchannel* channel;
    const xsshclientchannelnotice* notice;
    const xsshclientglobalnotice* global;
};

void xl6SshClientConfigInit(bool* ok, XL6SshClientConfig* output);
int xl6SshClientConnect(xvalue* engine, const XL6SshClientConfig* config, xstrview user, xstrview address, uint16 port,
    XL6SshClientHandler handler, void* data, const XL6SshStreamOwner* owner, uint64 affinity, xstrview version,
    XL6SshClient** output);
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

#endif