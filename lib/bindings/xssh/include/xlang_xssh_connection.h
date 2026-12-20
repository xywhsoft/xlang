#ifndef XLANG_XSSH_CONNECTION_H
#define XLANG_XSSH_CONNECTION_H

#include "xlang_xssh_channels.h"
#include "xlang_xssh_transport_core.h"

typedef struct XL6SshConnectionSession XL6SshConnectionSession;

/* Kind selects the fields of the native union. Names include both global
 * request names and channel types. All offsets are relative to input. */
typedef struct XL6SshConnectionPacket {
    uint32 Kind;
    bool HasReplyToken;
    uint64 ReplyToken;
    uint32 Recipient;
    uint32 Sender;
    uint32 Window;
    uint32 MaxPacket;
    uint32 Reason;
    uint32 Bytes;
    uint32 DataType;
    bool WantReply;
    XL6SshRange Name;
    XL6SshRange Fields;
    XL6SshRange Description;
    XL6SshRange Language;
    XL6SshRange Data;
} XL6SshConnectionPacket;

/* The session borrows channel and queue addresses until commit or abort.
 * The table is private, and structural changes are blocked while pending. */
struct XL6SshConnectionSession {
    xsshconnectionsession* state;
    xsshchannels channels;
    xsshreplyqueue replies;
    bool ready;
};

int xl6SshConnectionTargets(XL6SshConnectionSession* self, xbytesview payload, int64 local,
    xsshchannelcore** target, xsshreplyqueue** replies);
int xl6SshConnectionProject(XL6SshConnectionSession* self, const void* input,
    const xsshconnectionpacket* packet, XL6SshConnectionPacket* result);

extern const XL6_ForeignViewDescriptorV1 xl6SshConnectionPolicy;
int xl6SshConnectionInit(uint32 role, const xsshchannelsconfig* config, size_t replies, XL6SshConnectionSession** output);
int xl6SshConnectionInitDefault(uint32 role, size_t replies, XL6SshConnectionSession** output);
void xl6SshConnectionDrop(XL6SshConnectionSession* self);
void xl6SshConnectionClear(XL6SshConnectionSession* self);
void xl6SshConnectionFail(XL6SshConnectionSession* self);
int xl6SshConnectionBegin(XL6SshConnectionSession* self, XL6SshTransportCore* core);
bool xl6SshConnectionActive(XL6SshConnectionSession* self);
size_t xl6SshConnectionReplyCount(XL6SshConnectionSession* self);
size_t xl6SshConnectionCount(XL6SshConnectionSession* self);
uint32 xl6SshConnectionReadPending(XL6SshConnectionSession* self);
uint32 xl6SshConnectionWritePending(XL6SshConnectionSession* self);

int xl6SshConnectionOpen(XL6SshConnectionSession* self, uint32* local);
int xl6SshConnectionAccept(XL6SshConnectionSession* self, const XL6SshConnectionPacket* packet, uint32* local);
void xl6SshConnectionLookup(XL6SshConnectionSession* self, uint32 local, bool* found, XL6SshChannelInfo* result);
int xl6SshConnectionReserve(XL6SshConnectionSession* self, uint32 local, size_t capacity);
int xl6SshConnectionConsume(XL6SshConnectionSession* self, uint32 local, uint32 amount);
int xl6SshConnectionRemove(XL6SshConnectionSession* self, uint32 local);
int xl6SshConnectionDiscard(XL6SshConnectionSession* self, uint32 local);

int xl6SshConnectionWritePrepare(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, int64 local, uint64 token);
int xl6SshConnectionReadPrepare(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, XL6SshConnectionPacket* result);
int xl6SshConnectionWriteCommit(XL6SshConnectionSession* self, XL6SshTransportCore* core);
int xl6SshConnectionReadCommit(XL6SshConnectionSession* self, XL6SshTransportCore* core);
int xl6SshConnectionWriteAbort(XL6SshConnectionSession* self);
int xl6SshConnectionReadAbort(XL6SshConnectionSession* self);

static inline int xl6SshConnectionWritePrepareAll(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, int64 local, uint64 token)
{
    return xl6SshConnectionWritePrepare(self, core, input, length, NULL, local, token);
}

static inline int xl6SshConnectionReadPrepareAll(XL6SshConnectionSession* self, XL6SshTransportCore* core,
    const void* input, size_t length, XL6SshConnectionPacket* result)
{
    return xl6SshConnectionReadPrepare(self, core, input, length, NULL, result);
}

#endif
