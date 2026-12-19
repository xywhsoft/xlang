#ifndef XLANG_XSSH_TRANSPORT_CORE_H
#define XLANG_XSSH_TRANSPORT_CORE_H

#include "xlang_xssh_codec.h"
#include "xlang_xssh_messages.h"
#include "xlang_xssh_transport_state.h"

typedef struct XL6SshTransportCore {
    bool active;
    xsshtransportcore value;
} XL6SshTransportCore;
typedef XL6SshTransportCore* XL6SshTransportScope;
extern const XL6_ForeignViewDescriptorV1 xl6SshTransportCorePolicy;

int xl6SshTransportCoreCreate(uint32 role, double timer, const xsshrekeypolicy* policy,
                             uint32 limit, XL6SshTransportCore** output);
int xl6SshTransportCoreDefault(uint32 role, double timer, uint32 limit, XL6SshTransportCore** output);
void xl6SshTransportCoreDrop(XL6SshTransportCore* core);

static inline int xl6SshTransportCoreKexConfigure(
    XL6SshTransportCore* core, const void* client, size_t clientSize, const XL6SshRange* clientRange,
    const void* server, size_t serverSize, const XL6SshRange* serverRange,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules)
{
    xsshkexinit left, right;
    xsshkexnegotiation chosen;
    int code = xl6SshTransportProposals(client, clientSize, clientRange, server, serverSize, serverRange,
                                       selection, &left, &right, &chosen);
    if (code != XSSH_OK) return code;
    const bool localClient = core->value.State.Role == XSSH_ROLE_CLIENT;
    return xrtSshTransportCoreKexConfigure(&core->value, localClient ? &left : &right,
                                           localClient ? &right : &left, &chosen, rules);
}

static inline int xl6SshTransportCoreKexConfigureAll(
    XL6SshTransportCore* core, const void* client, size_t clientSize, const void* server, size_t serverSize,
    const XL6SshKexSelection* selection, const xsshtransportkexrules* rules)
{
    return xl6SshTransportCoreKexConfigure(core, client, clientSize, NULL, server, serverSize, NULL,
                                          selection, rules);
}

static inline int xl6SshTransportCoreInspect(XL6SshTransportCore* core, const void* data, size_t length,
                                            size_t position, xsshpacketneed* need)
{
    xsshreader reader = {{data, length}, position};
    *need = (xsshpacketneed){0};
    if (position > length) return XSSH_ERROR_ARGUMENT;
    return xrtSshTransportCoreInspect(&core->value, &reader, need);
}

static inline int xl6SshTransportCoreReadPrepare(XL6SshTransportCore* core, const void* data, size_t length,
    void* plain, size_t capacity, double timer, size_t position, XL6SshPacketView* out, size_t* next, bool* inPlain)
{
    xsshreader reader = {{data, length}, position};
    xsshpacketview packet;
    const bool useWorkspace = core->value.Codec.ReadMode != XSSH_PACKET_MODE_PLAIN;
    const bool clean = !xrtGetError();
    int code = position > length ? XSSH_ERROR_ARGUMENT :
        xrtSshTransportCoreReadPrepare(&core->value, &reader, &packet, plain, capacity, timer);
    xl6SshReadStatus(code, clean);
    *next = reader.Position;
    *inPlain = code == XSSH_OK && useWorkspace;
    *out = code == XSSH_OK ? xl6SshOffsets(&packet, useWorkspace ? plain : data) : (XL6SshPacketView){0};
    return code;
}

static inline int xl6SshTransportCoreWritePrepare(XL6SshTransportCore* core, void* data, size_t capacity,
    xbytesview payload, double timer, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    int code = xrtSshTransportCoreWritePrepareWithPadding(&core->value, &writer, payload,
                                                           xrtSshSecurePadding, NULL, timer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshTransportCoreWriteBuffer(XL6SshTransportCore* core, void* data, size_t capacity,
    const void* input, size_t length, const XL6SshRange* range, double timer, size_t size, size_t* next)
{
    xbytesview payload;
    *next = size;
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xl6SshTransportCoreWritePrepare(core, data, capacity, payload, timer, size, next);
}

static inline int xl6SshTransportCoreWriteBufferAll(XL6SshTransportCore* core, void* data, size_t capacity,
    const void* input, size_t length, double timer, size_t size, size_t* next)
{
    return xl6SshTransportCoreWriteBuffer(core, data, capacity, input, length, NULL, timer, size, next);
}

static inline int xl6SshTransportCoreWritePrepareWithPadding(XL6SshTransportCore* core, void* data, size_t capacity,
    xbytesview payload, double timer, XL6SshPadProc callback, void* user, size_t size, size_t* next)
{
    xsshwriter writer = {data, capacity, size};
    XL6SshPaddingSource source = {callback, user};
    int code = xrtSshTransportCoreWritePrepareWithPadding(&core->value, &writer, payload,
                                                           xl6SshPaddingInvoke, &source, timer);
    *next = writer.Size;
    return code;
}

static inline int xl6SshTransportCoreReadCommit(XL6SshTransportCore* core, double timer, uint32* decision)
{
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshTransportCoreReadCommit(&core->value, timer, &value);
    *decision = (uint32)value;
    return code;
}

static inline int xl6SshTransportCoreWriteCommit(XL6SshTransportCore* core, double timer, uint32* decision)
{
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshTransportCoreWriteCommit(&core->value, timer, &value);
    *decision = (uint32)value;
    return code;
}

static inline int xl6SshTransportCoreRekeyCheck(XL6SshTransportCore* core, double timer, uint32* decision)
{
    xsshrekeydecision value = XSSH_REKEY_NONE;
    int code = xrtSshTransportCoreRekeyCheck(&core->value, timer, &value);
    *decision = (uint32)value;
    return code;
}

static inline void xl6SshTransportCoreClear(XL6SshTransportCore* core)
{
    xrtSshTransportCoreClear(&core->value);
}

static inline void xl6SshTransportCoreClose(XL6SshTransportCore* core)
{
    xrtSshTransportCoreClose(&core->value);
}

static inline int xl6SshTransportCoreIdentificationCommit(XL6SshTransportCore* core, uint32 direction)
{
    return xrtSshTransportCoreIdentificationCommit(&core->value, (xsshtransportdirection)direction);
}

static inline bool xl6SshTransportCoreCanApplication(XL6SshTransportCore* core, uint32 direction)
{
    return xrtSshTransportCoreCanApplication(&core->value, (xsshtransportdirection)direction);
}

static inline bool xl6SshTransportCoreKexReplyNeeded(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreKexReplyNeeded(&core->value);
}

static inline bool xl6SshTransportCoreKexComplete(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreKexComplete(&core->value);
}

static inline bool xl6SshTransportCoreReadKeysPending(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreReadKeysPending(&core->value);
}

static inline bool xl6SshTransportCoreWriteKeysPending(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreWriteKeysPending(&core->value);
}

static inline bool xl6SshTransportCoreRekeyRequest(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreRekeyRequest(&core->value);
}

static inline int xl6SshTransportCoreReadAbort(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreReadAbort(&core->value);
}

static inline int xl6SshTransportCoreWriteAbort(XL6SshTransportCore* core)
{
    return xrtSshTransportCoreWriteAbort(&core->value);
}

static inline int xl6SshTransportCoreSetReadAesGcm(XL6SshTransportCore* core, xbytesview key, xbytesview iv, double timer)
{
    return xrtSshTransportCoreSetReadAesGcm(&core->value, key, iv, timer);
}

static inline int xl6SshTransportCoreSetWriteAesGcm(XL6SshTransportCore* core, xbytesview key, xbytesview iv, double timer)
{
    return xrtSshTransportCoreSetWriteAesGcm(&core->value, key, iv, timer);
}

static inline void xl6SshTransportCoreSnapshot(XL6SshTransportCore* core, xsshtransportstate* result)
{
    *result = core->value.State;
}

static inline void xl6SshTransportCoreBudget(XL6SshTransportCore* core, xsshrekeystate* result)
{
    *result = core->value.Rekey;
}

static inline void xl6SshTransportCoreWriteInfo(XL6SshTransportCore* core, xsshtransportpending* result)
{
    *result = core->value.Write;
}

static inline void xl6SshTransportCoreReadInfo(XL6SshTransportCore* core, xsshtransportpending* result)
{
    *result = core->value.Read;
}

static inline uint32 xl6SshTransportCoreWriteSequence(XL6SshTransportCore* core)
{
    return core->value.Codec.WriteSequence;
}

static inline uint32 xl6SshTransportCoreReadSequence(XL6SshTransportCore* core)
{
    return core->value.Codec.ReadSequence;
}

#endif
