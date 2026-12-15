#ifndef XLANG_XRUDP_SESSION_H
#define XLANG_XRUDP_SESSION_H

#include "xlang_xrudp_noise.h"
#include <string.h>

typedef XL6RudpTrustOwner XL6RudpSendOwner;
typedef int (*XL6RudpSend)(const void*, size_t, void*);
typedef int (*XL6RudpPathSend)(const void*, size_t, const xrudpaddress*, void*);

typedef struct XL6RudpSession {
    xrudpsession* Native;
    XL6RudpSend Send;
    void* User;
    XL6RudpSendOwner Owner;
    XL6RudpPathSend PathSend;
    void* PathUser;
    XL6RudpSendOwner PathOwner;
    bool InSend;
} XL6RudpSession;

extern const XL6_ForeignViewDescriptorV1 xl6RudpSessionPolicy;
int xl6RudpSessionAllocate(XL6RudpSend, void*, const XL6RudpSendOwner*, XL6RudpSession**);
unsigned int xl6RudpSessionCreate(XL6RudpSession*, const xrudpsessionconfig*, XL6RudpCipher*, uint64);
unsigned int xl6RudpSessionEnablePaths(XL6RudpSession*, const xrudpaddress*, XL6RudpPathSend, void*, const XL6RudpSendOwner*);
void xl6RudpSessionDrop(XL6RudpSession*);

static inline size_t xl6RudpPacketSize(const xbytesview* packet) { return packet->Size; }
static inline xbytesview xl6RudpPacketCopy(const xbytesview* packet) { return *packet; }

static inline bool xl6RudpPacketCopyTo(const xbytesview* packet, void* output, size_t capacity)
{
    if (!output || capacity < packet->Size) return false;
    memcpy(output, packet->Data, packet->Size);
    return true;
}

static inline void xl6RudpDestinationCopy(const xrudpaddress* address, xrudpaddress* output)
{
    *output = *address;
}

static inline int xl6RudpSessionAllocationSize(const xrudpsessionconfig* config, size_t* size)
{
    return xrtRudpSessionAllocationSize(config, size);
}

static inline int xl6RudpSessionState(const XL6RudpSession* session, xrudpsessionstate* state)
{
    return xrtRudpSessionState(session->Native, state);
}

static inline unsigned int xl6RudpSessionProbePath(XL6RudpSession* session, const xrudpaddress* candidate,
                                                   uint64 nowUs)
{
    return xrtRudpSessionProbePath(session->Native, candidate, nowUs);
}

static inline unsigned int xl6RudpSessionPathInput(XL6RudpSession* session, const xrudpaddress* source,
                                                   const void* packet, size_t size, uint64 nowUs)
{
    return xrtRudpSessionPathInput(session->Native, source, packet, size, nowUs);
}

static inline int xl6RudpSessionWrite(XL6RudpSession* session, const void* data, size_t size, size_t* written)
{
    return xrtRudpSessionWrite(session->Native, data, size, written);
}

static inline unsigned int xl6RudpSessionFinish(XL6RudpSession* session)
{
    return xrtRudpSessionFinish(session->Native);
}

static inline unsigned int xl6RudpSessionShutdown(XL6RudpSession* session, unsigned int timeoutMs)
{
    return xrtRudpSessionShutdown(session->Native, timeoutMs);
}

static inline int xl6RudpSessionRead(XL6RudpSession* session, void* output, size_t capacity, size_t* read)
{
    return xrtRudpSessionRead(session->Native, output, capacity, read);
}

static inline int xl6RudpSessionStreamOpen(XL6RudpSession* session, const xrudpstreamconfig* config,
                                           unsigned int* id)
{
    return xrtRudpSessionStreamOpen(session->Native, config, id);
}

static inline int xl6RudpSessionStreamState(const XL6RudpSession* session, unsigned int id,
                                            xrudpstreamstate* state)
{
    return xrtRudpSessionStreamState(session->Native, id, state);
}

static inline int xl6RudpSessionStreamWrite(XL6RudpSession* session, unsigned int id, const void* data,
                                            size_t size, size_t* written)
{
    return xrtRudpSessionStreamWrite(session->Native, id, data, size, written);
}

static inline int xl6RudpSessionStreamRead(XL6RudpSession* session, unsigned int id, void* output,
                                           size_t capacity, size_t* read)
{
    return xrtRudpSessionStreamRead(session->Native, id, output, capacity, read);
}

static inline unsigned int xl6RudpSessionMessageWrite(XL6RudpSession* session, unsigned int id, const void* data,
                                                      size_t size)
{
    return xrtRudpSessionMessageWrite(session->Native, id, data, size);
}

static inline int xl6RudpSessionMessagePeek(const XL6RudpSession* session, unsigned int id, size_t* size)
{
    return xrtRudpSessionMessagePeek(session->Native, id, size);
}

static inline int xl6RudpSessionMessageRead(XL6RudpSession* session, unsigned int id, void* output,
                                            size_t capacity, size_t* size)
{
    return xrtRudpSessionMessageRead(session->Native, id, output, capacity, size);
}

static inline unsigned int xl6RudpSessionStreamFinish(XL6RudpSession* session, unsigned int id)
{
    return xrtRudpSessionStreamFinish(session->Native, id);
}

static inline unsigned int xl6RudpSessionStreamReset(XL6RudpSession* session, unsigned int id,
                                                     unsigned int reason)
{
    return xrtRudpSessionStreamReset(session->Native, id, reason);
}

static inline unsigned int xl6RudpSessionStop(XL6RudpSession* session, unsigned int reason)
{
    return xrtRudpSessionStop(session->Native, reason);
}

static inline unsigned int xl6RudpSessionStreamStop(XL6RudpSession* session, unsigned int id, unsigned int reason)
{
    return xrtRudpSessionStreamStop(session->Native, id, reason);
}

static inline unsigned int xl6RudpSessionStreamRetire(XL6RudpSession* session, unsigned int id)
{
    return xrtRudpSessionStreamRetire(session->Native, id);
}

static inline int xl6RudpSessionStreamNextEvent(XL6RudpSession* session, xrudpstreamevent* event)
{
    return xrtRudpSessionStreamNextEvent(session->Native, event);
}

static inline unsigned int xl6RudpSessionDatagramConfigure(XL6RudpSession* session,
                                                           const xrudpdatagramchannel* channel)
{
    return xrtRudpSessionDatagramConfigure(session->Native, channel);
}

static inline int xl6RudpSessionDatagramChannelState(const XL6RudpSession* session, unsigned int channel,
                                                     xrudpdatagramchannelstate* state)
{
    return xrtRudpSessionDatagramChannelState(session->Native, channel, state);
}

static inline int xl6RudpSessionDatagramWrite(XL6RudpSession* session, unsigned int channel, const void* data,
                                              size_t size, uint64 nowUs, uint64 deadlineUs, uint64* sequence)
{
    return xrtRudpSessionDatagramWrite(session->Native, channel, data, size, nowUs, deadlineUs, sequence);
}

static inline int xl6RudpSessionDatagramPeek(const XL6RudpSession* session, xrudpdatagraminfo* info)
{
    return xrtRudpSessionDatagramPeek(session->Native, info);
}

static inline int xl6RudpSessionDatagramRead(XL6RudpSession* session, void* output, size_t capacity, uint64 nowUs,
                                             xrudpdatagraminfo* info)
{
    return xrtRudpSessionDatagramRead(session->Native, output, capacity, nowUs, info);
}

static inline unsigned int xl6RudpSessionInput(XL6RudpSession* session, const void* packet, size_t size,
                                               uint64 nowUs)
{
    return xrtRudpSessionInput(session->Native, packet, size, nowUs);
}

static inline int xl6RudpSessionPoll(XL6RudpSession* session, uint64 nowUs, uint64* dueUs)
{
    return xrtRudpSessionPoll(session->Native, nowUs, dueUs);
}

static inline unsigned int xl6RudpSessionAbort(XL6RudpSession* session, unsigned int reason)
{
    return xrtRudpSessionAbort(session->Native, (xrudpresult)reason);
}

#endif
