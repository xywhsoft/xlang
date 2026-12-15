#ifndef XLANG_XRUDP_ENDPOINT_H
#define XLANG_XRUDP_ENDPOINT_H

#include "xlang_xrudp_noise.h"

typedef struct XL6RudpEndpointConfig {
    xrudpsessionconfig Session;
    uint64_t HandshakeTimeoutUs;
    size_t MemoryLimit;
    uint32_t MaxPeers;
    uint32_t MaxHalfOpen;
    uint32_t HandshakesPerSecond;
    uint32_t AddressHandshakesPerSecond;
    bool Listen;
    bool ConnectivityChecks;
    uint32_t ConnectivityTimeoutMs;
    uint32_t AsyncOperations;
    size_t AsyncBytes;
    uint32_t SendBatch;
} XL6RudpEndpointConfig;

typedef struct XL6RudpHandlers {
    void (*Open)(xrudpendpoint* e, void* data);
    void (*Confirmed)(xrudpendpoint* e, xrudppeer* p, void* data);
    void (*PeerClose)(xrudpendpoint* e, xrudppeer* p, unsigned int reason, void* data);
    void (*Close)(xrudpendpoint* e, unsigned int reason, const xerror* error, void* data);
    void (*Changed)(xrudpendpoint* e, xrudppeer* p, uint32_t events, void* data);
    void (*StreamChanged)(xrudpendpoint* e, xrudppeer* p, const xrudpstreamevent* event, void* data);
    XL6RudpTrust Trust;
    void* Data;
} XL6RudpHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6RudpEndpointPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpPeerPolicy;

int xl6RudpEndpointBind(xvalue*, const xnetaddr*, const XL6RudpEndpointConfig*,
                         const void*, size_t, const void*, size_t, const void*, size_t, const void*, size_t,
                         const XL6RudpHandlers*, const XL6RudpTrustOwner*, xrudpendpoint**);

static inline void xl6RudpEndpointConfigInit(XL6RudpEndpointConfig* config)
{
    xrudpendpointconfig defaults;
    xrtRudpEndpointConfigInit(&defaults);
    config->Session = defaults.Session;
    config->HandshakeTimeoutUs = defaults.HandshakeTimeoutUs;
    config->MemoryLimit = defaults.MemoryLimit;
    config->MaxPeers = defaults.MaxPeers;
    config->MaxHalfOpen = defaults.MaxHalfOpen;
    config->HandshakesPerSecond = defaults.HandshakesPerSecond;
    config->AddressHandshakesPerSecond = defaults.AddressHandshakesPerSecond;
    config->Listen = defaults.Listen;
    config->ConnectivityChecks = defaults.ConnectivityChecks;
    config->ConnectivityTimeoutMs = defaults.ConnectivityTimeoutMs;
    config->AsyncOperations = defaults.AsyncOperations;
    config->AsyncBytes = defaults.AsyncBytes;
    config->SendBatch = defaults.SendBatch;
}

static inline int xl6RudpLoopback(xnetaddr* local, unsigned int family, unsigned short port)
{
    return xrtNetAddrLoopback(local, (xnetfamily)family, port);
}

static inline void xl6RudpEndpointRollback(xrudpendpoint* e)
{
    if (!e) return;
    (void)xrtRudpEndpointClose(e);
    xrtRudpEndpointDestroy(e);
}

static inline int xl6RudpEndpointRef(xrudpendpoint* e, xrudpendpoint** output)
{
    *output = xrtRudpEndpointRef(e);
    return *output ? XRUDP_OK : XRUDP_ARGUMENT;
}

static inline int xl6RudpPeerRef(xrudppeer* p, xrudppeer** output)
{
    *output = xrtRudpPeerRef(p);
    return *output ? XRUDP_OK : XRUDP_ARGUMENT;
}

static inline unsigned int xl6RudpErrorKind(const xerror* error) { return xrtErrorKind(error); }
static inline void xl6RudpStreamEventCopy(const xrudpstreamevent* event, xrudpstreamevent* output)
{
    *output = *event;
}

static inline int xl6RudpEndpointInfo(const xrudpendpoint* e, xrudpendpointinfo* output)
{
    return xrtRudpEndpointInfo(e, output);
}

static inline int xl6RudpEndpointCheckInfo(const xrudpendpoint* e, xrudpcheckstate* output)
{
    return xrtRudpEndpointCheckInfo(e, output);
}

static inline int xl6RudpEndpointConnect(xrudpendpoint* e, const xnetaddr* remote,
                                        const void* pin, size_t pinSize, const void* scope, size_t scopeSize,
                                        const void* context, size_t contextSize, xrudppeer** output)
{
    *output = NULL;
    if (pinSize != 32 || scopeSize != 16 || (context ? contextSize != 32 : contextSize != 0))
        return XRUDP_ARGUMENT;
    xrudpconnectconfig config = {pin, scope, context};
    return xrtRudpEndpointConnect(e, remote, &config, output);
}

static inline int xl6RudpPeerInfo(const xrudppeer* p, xrudphandshakeinfo* info, xnetaddr* address)
{
    return xrtRudpPeerInfo(p, info, address);
}

static inline int xl6RudpPeerSessionState(const xrudppeer* peer, xrudpsessionstate* state)
{
    return xrtRudpPeerSessionState(peer, state);
}

static inline int xl6RudpPeerWrite(xrudppeer* peer, const void* data, size_t size, size_t* written)
{
    return xrtRudpPeerWrite(peer, data, size, written);
}

static inline int xl6RudpPeerRead(xrudppeer* peer, void* output, size_t capacity, size_t* read)
{
    return xrtRudpPeerRead(peer, output, capacity, read);
}

static inline int xl6RudpPeerStreamOpen(xrudppeer* peer, const xrudpstreamconfig* config,
                                           unsigned int* id)
{
    return xrtRudpPeerStreamOpen(peer, config, id);
}

static inline int xl6RudpPeerStreamState(const xrudppeer* peer, unsigned int id,
                                            xrudpstreamstate* state)
{
    return xrtRudpPeerStreamState(peer, id, state);
}

static inline int xl6RudpPeerStreamWrite(xrudppeer* peer, unsigned int id, const void* data,
                                            size_t size, size_t* written)
{
    return xrtRudpPeerStreamWrite(peer, id, data, size, written);
}

static inline int xl6RudpPeerStreamRead(xrudppeer* peer, unsigned int id, void* output,
                                           size_t capacity, size_t* read)
{
    return xrtRudpPeerStreamRead(peer, id, output, capacity, read);
}

static inline int xl6RudpPeerMessagePeek(const xrudppeer* peer, unsigned int id, size_t* size)
{
    return xrtRudpPeerMessagePeek(peer, id, size);
}

static inline int xl6RudpPeerMessageRead(xrudppeer* peer, unsigned int id, void* output,
                                            size_t capacity, size_t* size)
{
    return xrtRudpPeerMessageRead(peer, id, output, capacity, size);
}

static inline int xl6RudpPeerDatagramChannelState(const xrudppeer* peer, unsigned int channel,
                                                     xrudpdatagramchannelstate* state)
{
    return xrtRudpPeerDatagramChannelState(peer, channel, state);
}

static inline int xl6RudpPeerDatagramWrite(xrudppeer* peer, unsigned int channel, const void* data,
                                              size_t size, uint64 lifetimeUs, uint64* sequence)
{
    return xrtRudpPeerDatagramWrite(peer, channel, data, size, lifetimeUs, sequence);
}

static inline int xl6RudpPeerDatagramPeek(const xrudppeer* peer, xrudpdatagraminfo* info)
{
    return xrtRudpPeerDatagramPeek(peer, info);
}

static inline int xl6RudpPeerDatagramRead(xrudppeer* peer, void* output, size_t capacity,
                                             xrudpdatagraminfo* info)
{
    return xrtRudpPeerDatagramRead(peer, output, capacity, info);
}

static inline void xl6RudpDiscoveryCopy(const xrudpdiscoverystate* view, xrudpdiscoverystate* output)
{
    *output = *view;
}

static inline void xl6RudpPunchCopy(const xrudppunchstate* view, xrudppunchstate* output)
{
    *output = *view;
}

int xl6RudpEndpointDiscover(xrudpendpoint*, const xnetaddr*, unsigned int, bool, xrudpdiscoveryproc, void*,
                             const XL6RudpTrustOwner*, uint64*);
int xl6RudpEndpointPunch(xrudpendpoint*, const xnetaddr*, size_t, unsigned int, xrudppunchproc, void*,
                          const XL6RudpTrustOwner*, uint64*);

#endif
