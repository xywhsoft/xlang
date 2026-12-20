#ifndef XLANG_XSSH_SESSION_CORE_H
#define XLANG_XSSH_SESSION_CORE_H

#include "xlang_xssh_kex_exchange.h"
#include "xlang_xssh_auth_session.h"
#include "xlang_xssh_connection.h"

typedef struct XL6SshSessionCore XL6SshSessionCore;
typedef XL6SshSessionCore* XL6SshSessionScope;
typedef struct XL6SshSessionPacket {
    uint32 Kind;
    uint32 Number;
    uint32 Kex;
    uint32 Auth;
    uint32 UnimplementedSequence;
    XL6SshRange Payload;
    XL6SshConnectionPacket Connection;
} XL6SshSessionPacket;

struct XL6SshSessionCore {
    xsshsessioncore* state;
    XL6SshConnectionSession route;
    XL6SshPool* pool;
    XL6SshKexRef access;
    uint8 host[2][sizeof(((XL6SshKexRef*)0)->peer)];
    unsigned slot;
    bool active;
    /* A split write must outlive its caller's span until WriteBind.
     * Combined writes never allocate or retain this copy. */
    uint8* staged;
    size_t used;
};

int xl6SshSessionProject(XL6SshSessionCore* self, const void* input, const xsshsessionpacket* value,
    XL6SshSessionPacket* packet);
extern const XL6_ForeignViewDescriptorV1 xl6SshSessionCorePolicy;
int xl6SshSessionCoreInit(uint32 role, const xsshchannelsconfig* config, size_t capacity,
    XL6SshPool* pool, XL6SshSessionCore** output);
int xl6SshSessionCoreInitDefault(uint32 role, size_t capacity, XL6SshSessionCore** output);
int xl6SshSessionCoreInitConfig(uint32 role, const xsshchannelsconfig* config, size_t capacity, XL6SshSessionCore** output);
void xl6SshSessionCoreClear(XL6SshSessionCore* self);
void xl6SshSessionCoreDrop(XL6SshSessionCore* self);
void xl6SshSessionCoreFail(XL6SshSessionCore* self);
uint32 xl6SshSessionCorePhase(XL6SshSessionCore* self, XL6SshTransportCore* core);
uint32 xl6SshSessionCoreAction(XL6SshSessionCore* self, XL6SshTransportCore* core);
uint32 xl6SshSessionCoreWritePending(XL6SshSessionCore* self);
uint32 xl6SshSessionCoreReadPending(XL6SshSessionCore* self);
bool xl6SshSessionCoreWriteBound(XL6SshSessionCore* self);
int xl6SshSessionCoreVersionPrepare(XL6SshSessionCore* self, XL6SshTransportCore* core, uint32 direction, xstrview version);
int xl6SshSessionCoreVersionCommit(XL6SshSessionCore* self, XL6SshTransportCore* core);
int xl6SshSessionCoreVersionAbort(XL6SshSessionCore* self, XL6SshTransportCore* core);
int xl6SshSessionCoreKexBegin(XL6SshSessionCore* self, XL6SshTransportCore* core, xbytesview host);
int xl6SshSessionCoreKexBeginWithPrivate(XL6SshSessionCore* self, XL6SshTransportCore* core, xbytesview host,
    const void* data, size_t length);
bool xl6SshSessionCoreKex(XL6SshSessionCore* self, XL6SshKexVisit visit, void* context);
bool xl6SshSessionCoreKexConst(XL6SshSessionCore* self, XL6SshKexInspect inspect, void* context);
int xl6SshSessionCoreAuthBegin(XL6SshSessionCore* self, XL6SshTransportCore* core, const xsshauthguardpolicy* policy, double timer);
int xl6SshSessionCoreAuthBeginDefault(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer);
int xl6SshSessionCoreAuth(XL6SshSessionCore* self, double timer, uint32* decision);
int xl6SshSessionCoreAuthConst(XL6SshSessionCore* self, xsshauthguard* budget);
uint32 xl6SshSessionCoreAuthEvent(XL6SshSessionCore* self);
bool xl6SshSessionCoreConnectionConst(XL6SshSessionCore* self);
int xl6SshSessionCoreConnection(XL6SshSessionCore* self, uint32* local);
int xl6SshSessionCoreAccept(XL6SshSessionCore* self, const XL6SshConnectionPacket* packet, uint32* local);
int xl6SshSessionCoreConsume(XL6SshSessionCore* self, uint32 local, uint32 amount);
int xl6SshSessionCoreRemove(XL6SshSessionCore* self, uint32 local);
int xl6SshSessionCoreDiscard(XL6SshSessionCore* self, uint32 local);
int xl6SshSessionCoreReserve(XL6SshSessionCore* self, uint32 local, size_t capacity);
void xl6SshSessionCoreLookup(XL6SshSessionCore* self, uint32 local, bool* found, XL6SshChannelInfo* info);
size_t xl6SshSessionCoreReplyCount(XL6SshSessionCore* self);
size_t xl6SshSessionCoreCount(XL6SshSessionCore* self);
int xl6SshSessionCoreWritePrepare(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, double timer, int64 local, uint64 token, uint32* kind);
int xl6SshSessionCoreWriteBind(XL6SshSessionCore* self, XL6SshTransportCore* core,
    void* wire, size_t capacity, double timer, size_t* size);
int xl6SshSessionCoreWriteTogether(XL6SshSessionCore* self, XL6SshTransportCore* core,
    void* wire, size_t capacity, const void* input, size_t length, const XL6SshRange* range,
    double timer, int64 local, uint64 token, uint32* kind, size_t* size);
int xl6SshSessionCoreWriteCommit(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer);
int xl6SshSessionCoreWriteAbort(XL6SshSessionCore* self, XL6SshTransportCore* core);
int xl6SshSessionCoreReadPrepare(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, const XL6SshRange* range, double timer, XL6SshSessionPacket* packet);
int xl6SshSessionCoreReadCommit(XL6SshSessionCore* self, XL6SshTransportCore* core, double timer);
int xl6SshSessionCoreReadAbort(XL6SshSessionCore* self);

static inline int xl6SshSessionCoreWritePrepareAll(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, double timer, int64 local, uint64 token, uint32* kind)
{
    return xl6SshSessionCoreWritePrepare(self, core, input, length, NULL, timer, local, token, kind);
}

static inline int xl6SshSessionCoreWriteTogetherAll(XL6SshSessionCore* self, XL6SshTransportCore* core,
    void* wire, size_t capacity, const void* input, size_t length, double timer, int64 local, uint64 token,
    uint32* kind, size_t* size)
{
    return xl6SshSessionCoreWriteTogether(self, core, wire, capacity, input, length, NULL, timer, local, token, kind, size);
}

static inline int xl6SshSessionCoreReadPrepareAll(XL6SshSessionCore* self, XL6SshTransportCore* core,
    const void* input, size_t length, double timer, XL6SshSessionPacket* packet)
{
    return xl6SshSessionCoreReadPrepare(self, core, input, length, NULL, timer, packet);
}

#endif
