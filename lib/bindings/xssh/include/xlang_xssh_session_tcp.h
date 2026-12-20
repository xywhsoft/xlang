#ifndef XLANG_XSSH_SESSION_TCP_H
#define XLANG_XSSH_SESSION_TCP_H

#include "xlang_xssh_transport_tcp.h"
#include "xlang_xssh_session_core.h"
#include "xlang_xssh_identity.h"

typedef struct XL6SshSessionTcp XL6SshSessionTcp;
typedef XL6SshSessionTcp* XL6SshSessionTcpScope;
typedef struct XL6SshSessionTcpPacket {
    XL6SshPacketView Transport;
    XL6SshSessionPacket Session;
} XL6SshSessionTcpPacket;

typedef struct XL6SshClientCoreConfig {
    xsshauthguardpolicy AuthGuard;
    size_t OutputInitial;
    size_t OutputLimit;
    bool ProbeNone;
} XL6SshClientCoreConfig;

void xl6SshClientCoreConfigInit(bool* ok, XL6SshClientCoreConfig* config);
int xl6SshClientCoreInit(XL6SshSessionTcp* self, const XL6SshClientCoreConfig* config, xstrview user, xstrview version);
int xl6SshClientCoreDefault(XL6SshSessionTcp* self, xstrview user);
bool xl6SshClientCoreClear(XL6SshSessionTcp* self);
int xl6SshClientCoreNext(XL6SshSessionTcp* self, double timer, uint32* kind);
int xl6SshClientCoreObserve(XL6SshSessionTcp* self);
int xl6SshClientCoreHostKeyAccept(XL6SshSessionTcp* self);
int xl6SshClientCoreHostKeyReject(XL6SshSessionTcp* self);
int xl6SshClientCoreAuthMethods(XL6SshSessionTcp* self, void* output, size_t capacity, size_t* size, bool* partial);
int xl6SshClientPasswordAuth(XL6SshSessionTcp* self, const void* data, size_t size, double timer, uint32* kind);
int xl6SshClientEd25519Auth(XL6SshSessionTcp* self, const void* input, size_t length,
                           const XL6SshEd25519IdentityView* view, double timer, uint32* kind);

extern const XL6_ForeignViewDescriptorV1 xl6SshSessionTcpPolicy;

void xl6SshSessionTcpConfigInit(uint32 role, bool* ok, xsshtransporttcpconfig* output);
int xl6SshSessionTcpInit(const xsshtransporttcpconfig* config, const xsshchannelsconfig* channels,
    double timer, size_t limit, size_t capacity, XL6SshSessionTcp** output);
int xl6SshSessionTcpConfig(const xsshtransporttcpconfig* config, double timer, size_t limit,
    size_t capacity, XL6SshSessionTcp** output);
int xl6SshSessionTcpDefault(uint32 role, double timer, size_t limit, size_t capacity, XL6SshSessionTcp** output);
void xl6SshSessionTcpClear(XL6SshSessionTcp* self);
void xl6SshSessionTcpDrop(XL6SshSessionTcp* self);
uint32 xl6SshSessionTcpPhase(XL6SshSessionTcp* self);
uint32 xl6SshSessionTcpAction(XL6SshSessionTcp* self);
bool xl6SshSessionTcpTransport(XL6SshSessionTcp* self);
void xl6SshSessionTcpTransportConst(XL6SshSessionTcp* self, xsshtransportstate* state);
bool xl6SshSessionTcpCore(XL6SshSessionTcp* self, XL6SshKexVisit visit, void* context);
bool xl6SshSessionTcpCoreConst(XL6SshSessionTcp* self, XL6SshKexInspect inspect, void* context);
int xl6SshSessionTcpKexBegin(XL6SshSessionTcp* self, xbytesview host);
int xl6SshSessionTcpKexBeginWithPrivate(XL6SshSessionTcp* self, xbytesview host, const void* data, size_t length);
int xl6SshSessionTcpAuthBegin(XL6SshSessionTcp* self, const xsshauthguardpolicy* policy, double timer);
int xl6SshSessionTcpAuthDefault(XL6SshSessionTcp* self, double timer);
size_t xl6SshSessionTcpInputSize(XL6SshSessionTcp* self);
size_t xl6SshSessionTcpInputLimit(XL6SshSessionTcp* self);
int xl6SshSessionTcpFeed(XL6SshSessionTcp* self, const void* input, size_t length, const XL6SshRange* range);
uint32 xl6SshSessionTcpReadPending(XL6SshSessionTcp* self);
uint32 xl6SshSessionTcpWritePending(XL6SshSessionTcp* self);
int xl6SshSessionTcpIdentificationWritePrepare(XL6SshSessionTcp* self, xstrview version);
int xl6SshSessionTcpIdentificationReadPrepare(XL6SshSessionTcp* self, XL6SshRange* version);
int xl6SshSessionTcpWritePrepare(XL6SshSessionTcp* self, const void* input, size_t length, const XL6SshRange* range,
    double timer, int64 local, uint64 token, uint32* kind);
int xl6SshSessionTcpWritePrepareWithPadding(XL6SshSessionTcp* self, xbytesview payload, double timer,
    XL6SshPadProc callback, void* context, int64 local, uint64 token, uint32* kind);
int xl6SshSessionTcpWriteSubmit(XL6SshSessionTcp* self, xvalue* stream, double timer, uint32* decision);
int xl6SshSessionTcpWriteAbort(XL6SshSessionTcp* self);
size_t xl6SshSessionTcpWriteSize(XL6SshSessionTcp* self);
int xl6SshSessionTcpReadInspect(XL6SshSessionTcp* self, xsshpacketneed* need);
int xl6SshSessionTcpReadPrepare(XL6SshSessionTcp* self, double timer, XL6SshSessionTcpPacket* packet);
int xl6SshSessionTcpCopyInput(XL6SshSessionTcp* self, void* data, size_t capacity,
    const XL6SshRange* range, size_t* required);
int xl6SshSessionTcpReadCommit(XL6SshSessionTcp* self, double timer, uint32* decision);
int xl6SshSessionTcpReadAbort(XL6SshSessionTcp* self);
int xl6SshSessionTcpAuth(XL6SshSessionTcp* self, double timer, uint32* decision);
int xl6SshSessionTcpAuthConst(XL6SshSessionTcp* self, xsshauthguard* budget);
uint32 xl6SshSessionTcpAuthEvent(XL6SshSessionTcp* self);
bool xl6SshSessionTcpConnectionConst(XL6SshSessionTcp* self);
int xl6SshSessionTcpConnection(XL6SshSessionTcp* self, uint32* local);
int xl6SshSessionTcpAccept(XL6SshSessionTcp* self, const XL6SshConnectionPacket* packet, uint32* local);
int xl6SshSessionTcpConsume(XL6SshSessionTcp* self, uint32 local, uint32 amount);
int xl6SshSessionTcpRemove(XL6SshSessionTcp* self, uint32 local);
int xl6SshSessionTcpDiscard(XL6SshSessionTcp* self, uint32 local);
int xl6SshSessionTcpReserve(XL6SshSessionTcp* self, uint32 local, size_t capacity);
void xl6SshSessionTcpLookup(XL6SshSessionTcp* self, uint32 local, bool* found, XL6SshChannelInfo* info);
size_t xl6SshSessionTcpCount(XL6SshSessionTcp* self);
size_t xl6SshSessionTcpReplyCount(XL6SshSessionTcp* self);

bool xl6SshSessionReaderInit(XL6SshSessionTcp* self);
bool xl6SshSessionReaderClear(XL6SshSessionTcp* self);
uint32 xl6SshSessionReaderState(XL6SshSessionTcp* self);
bool xl6SshSessionReaderSession(XL6SshSessionTcp* self);
uint32 xl6SshSessionReaderSessionConst(XL6SshSessionTcp* self);
int xl6SshSessionReaderHostKey(XL6SshSessionTcp* self, void* data, size_t capacity, size_t* size);
int xl6SshSessionReaderAbort(XL6SshSessionTcp* self);
int xl6SshSessionReaderPrepare(XL6SshSessionTcp* self, double timer, XL6SshSessionTcpPacket* packet);
int xl6SshSessionReaderCommit(XL6SshSessionTcp* self, double timer, uint32* decision);

static inline int xl6SshSessionTcpFeedAll(XL6SshSessionTcp* self, const void* input, size_t length)
{
    return xl6SshSessionTcpFeed(self, input, length, NULL);
}

static inline int xl6SshSessionTcpWritePrepareAll(XL6SshSessionTcp* self, const void* input, size_t length,
    double timer, int64 local, uint64 token, uint32* kind)
{
    return xl6SshSessionTcpWritePrepare(self, input, length, NULL, timer, local, token, kind);
}

#endif
