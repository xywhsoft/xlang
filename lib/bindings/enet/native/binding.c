#include <enet/enet.h>
#include <stdlib.h>
#include <string.h>
#include "xl_enet.h"

enum {
    BAD_ARGUMENT = -1, NO_MEMORY = -2, INIT_FAILED = -3, BIND_FAILED = -4,
    RESOLVE_FAILED = -5, NO_SLOT = -6, STALE = -7, NOT_CONNECTED = -8,
    BAD_CHANNEL = -9, TOO_LARGE = -10, SEND_FAILED = -11, SERVICE_FAILED = -12,
    QUEUE_FULL = -13, UNSEQUENCED_TOO_LARGE = -14
};

const char *xl_enet_error(int code) {
    switch (code) {
    case BAD_ARGUMENT: return "Invalid ENet parameter";
    case NO_MEMORY: return "ENet allocation failed";
    case INIT_FAILED: return "ENet platform initialization failed";
    case BIND_FAILED: return "Cannot bind ENet UDP socket";
    case RESOLVE_FAILED: return "Cannot resolve ENet IPv4 address";
    case NO_SLOT: return "No free ENet peer slot";
    case STALE: return "ENet peer is no longer active";
    case NOT_CONNECTED: return "ENet peer is not connected";
    case BAD_CHANNEL: return "Invalid ENet channel";
    case TOO_LARGE: return "ENet packet exceeds host limit";
    case QUEUE_FULL: return "ENet outgoing queue is full";
    case UNSEQUENCED_TOO_LARGE: return "Unsequenced ENet packet would require fragmentation";
    case SEND_FAILED: return "Cannot queue ENet packet";
    case SERVICE_FAILED: return "Cannot service ENet host";
    default: return "ENet error";
    }
}

struct xl_enet_host {
    ENetHost *native;
    size_t serial;
    size_t queued_bytes;
    size_t queued_packets;
    size_t queue_limit;
    ENetEvent event;
    size_t current;
    ENetAddress address;
    char ip[32];
    size_t ids[];
};

// The low 12 bits identify a host slot. Reusing a slot never revives a detached peer.
static size_t assign(xl_enet_host *h, ENetPeer *peer) {
    size_t index = (size_t)(peer - h->native->peers);
    h->serial = (h->serial + 1) & (SIZE_MAX >> 13);
    if (!h->serial) h->serial = 1;
    h->ids[index] = (h->serial << 12) | index;
    return h->ids[index];
}

static ENetPeer *lookup(xl_enet_host *h, size_t id) {
    size_t index = id & 4095;
    if (!id || index >= h->native->peerCount || h->ids[index] != id) return NULL;
    return &h->native->peers[index];
}

// ENet 1.3.18's range coder assumes every scatter/gather element has a first
// byte. Declining compression for this datagram preserves a true empty payload.
static size_t ENET_CALLBACK compress_datagram(void *ctx, const ENetBuffer *parts, size_t count,
                                              size_t length, enet_uint8 *out, size_t capacity) {
    for (size_t i = 0; i < count; ++i)
        if (!parts[i].dataLength) return 0;
    return enet_range_coder_compress(ctx, parts, count, length, out, capacity);
}

int xl_enet_open(const char *ip, int port, int peers, int channels, int packet_limit,
                 int queue_limit, int compress, int checksum, xl_enet_host **out) {
    *out = NULL;
    if (!ip || port < 0 || port > 65535 || peers < 1 || peers > ENET_PROTOCOL_MAXIMUM_PEER_ID ||
        channels < 1 || channels > 255 || packet_limit < 1 ||
        packet_limit > ENET_HOST_DEFAULT_MAXIMUM_PACKET_SIZE || queue_limit < 1)
        return BAD_ARGUMENT;
    if (enet_initialize() != 0) return INIT_FAILED;
    xl_enet_host *h = calloc(1, sizeof(*h) + (size_t)peers * sizeof(size_t));
    if (!h) {
        enet_deinitialize();
        return NO_MEMORY;
    }
    ENetAddress local = {0};
    local.port = (enet_uint16)port;
    if (enet_address_set_host_ip(&local, ip) < 0) {
        xl_enet_close(h);
        return BAD_ARGUMENT;
    }
    h->native = enet_host_create(&local, (size_t)peers, (size_t)channels, 0, 0);
    if (!h->native) {
        xl_enet_close(h);
        return BIND_FAILED;
    }
    h->native->maximumPacketSize = (size_t)packet_limit;
    h->queue_limit = (size_t)queue_limit;
    if (checksum) h->native->checksum = enet_crc32;
    if (compress && enet_host_compress_with_range_coder(h->native) != 0) {
        xl_enet_close(h);
        return NO_MEMORY;
    }
    if (compress) h->native->compressor.compress = compress_datagram;
    *out = h;
    return 0;
}

void xl_enet_clear(xl_enet_host *h) {
    if (h->event.packet) enet_packet_destroy(h->event.packet);
    memset(&h->event, 0, sizeof(h->event));
}

void xl_enet_close(xl_enet_host *h) {
    if (!h) return;
    xl_enet_clear(h);
    // Destroying the host also releases queued packets, whose callbacks still use h.
    if (h->native) enet_host_destroy(h->native);
    free(h);
    enet_deinitialize();
}

int xl_enet_port(xl_enet_host *h) { return h->native->address.port; }

int xl_enet_connect(xl_enet_host *h, const char *name, int port, int channels, size_t data) {
    if (!name || port < 1 || port > 65535 || channels < 1 ||
        (size_t)channels > h->native->channelLimit || data > UINT32_MAX)
        return BAD_ARGUMENT;
    ENetAddress remote = {0};
    remote.port = (enet_uint16)port;
    if (enet_address_set_host_ip(&remote, name) < 0 && enet_address_set_host(&remote, name) < 0)
        return RESOLVE_FAILED;
    ENetPeer *peer = enet_host_connect(h->native, &remote, (size_t)channels, (enet_uint32)data);
    if (!peer) return NO_SLOT;
    h->current = assign(h, peer);
    h->address = peer->address;
    return 0;
}

size_t xl_enet_id(xl_enet_host *h) { return h->current; }
int xl_enet_remote_port(xl_enet_host *h) { return h->address.port; }
const char *xl_enet_address(xl_enet_host *h) {
    return enet_address_get_host_ip(&h->address, h->ip, sizeof(h->ip)) == 0 ? h->ip : "";
}

size_t xl_enet_stat(xl_enet_host *h, int field) {
    switch (field) {
    case 0: return h->native->connectedPeers;
    case 1: return h->native->totalSentPackets;
    case 2: return h->native->totalReceivedPackets;
    case 3: return h->native->totalSentData;
    case 4: return h->native->totalReceivedData;
    case 5: return h->queued_packets;
    case 6: return h->queued_bytes;
    default: return 0;
    }
}

void xl_enet_flush(xl_enet_host *h) { enet_host_flush(h->native); }

int xl_enet_service(xl_enet_host *h, int timeout) {
    xl_enet_clear(h);
    if (timeout < 0) return BAD_ARGUMENT;
    int result = enet_host_service(h->native, &h->event, (enet_uint32)timeout);
    if (result < 0) return SERVICE_FAILED;
    if (!result) return 0;
    ENetPeer *peer = h->event.peer;
    size_t index = (size_t)(peer - h->native->peers);
    h->current = h->ids[index] ? h->ids[index] : assign(h, peer);
    h->address = peer->address;
    if (h->event.type == ENET_EVENT_TYPE_DISCONNECT) h->ids[index] = 0;
    return (int)h->event.type;
}

size_t xl_enet_data(xl_enet_host *h) { return h->event.data; }
int xl_enet_channel(xl_enet_host *h) { return h->event.channelID; }
int xl_enet_flags(xl_enet_host *h) {
    return h->event.packet ? (int)h->event.packet->flags : 0;
}

xbytesview xl_enet_payload(xl_enet_host *h) {
    ENetPacket *packet = h->event.packet;
    xbytesview result = {(const unsigned char *)"", 0};
    if (packet && packet->dataLength) result = (xbytesview){packet->data, packet->dataLength};
    return result;
}

int xl_enet_state(xl_enet_host *h, size_t id) {
    ENetPeer *peer = lookup(h, id);
    return peer ? (int)peer->state : ENET_PEER_STATE_DISCONNECTED;
}

int xl_enet_channels(xl_enet_host *h, size_t id) {
    ENetPeer *peer = lookup(h, id);
    return peer ? (int)peer->channelCount : STALE;
}

int xl_enet_rtt(xl_enet_host *h, size_t id) {
    ENetPeer *peer = lookup(h, id);
    return peer ? (int)peer->roundTripTime : STALE;
}

int xl_enet_timeout(xl_enet_host *h, size_t id, int limit, int minimum, int maximum) {
    ENetPeer *peer = lookup(h, id);
    if (!peer) return STALE;
    if (limit < 1 || minimum < 1 || maximum < minimum) return BAD_ARGUMENT;
    enet_peer_timeout(peer, (enet_uint32)limit, (enet_uint32)minimum, (enet_uint32)maximum);
    return 0;
}

int xl_enet_ping(xl_enet_host *h, size_t id) {
    ENetPeer *peer = lookup(h, id);
    if (!peer) return STALE;
    if (peer->state != ENET_PEER_STATE_CONNECTED) return NOT_CONNECTED;
    enet_peer_ping(peer);
    return 0;
}

int xl_enet_disconnect(xl_enet_host *h, size_t id, size_t data, int mode) {
    ENetPeer *peer = lookup(h, id);
    if (!peer) return STALE;
    if (data > UINT32_MAX) return BAD_ARGUMENT;
    if (mode == 2 || mode == 3) {
        if (mode == 2) enet_peer_disconnect_now(peer, (enet_uint32)data);
        else enet_peer_reset(peer);
        h->ids[id & 4095] = 0;
        return 0;
    }
    if (peer->state != ENET_PEER_STATE_CONNECTED) return NOT_CONNECTED;
    if (mode == 1) enet_peer_disconnect_later(peer, (enet_uint32)data);
    else enet_peer_disconnect(peer, (enet_uint32)data);
    return 0;
}

static void ENET_CALLBACK released(ENetPacket *packet) {
    xl_enet_host *h = packet->userData;
    h->queued_bytes -= packet->dataLength;
    --h->queued_packets;
}

static int fits(ENetPeer *peer, int channel, int flags, size_t length) {
    if ((size_t)channel >= peer->channelCount) return BAD_CHANNEL;
    if (flags == ENET_PACKET_FLAG_UNSEQUENCED &&
        length + sizeof(ENetProtocolHeader) + sizeof(ENetProtocolSendFragment) +
        (peer->host->checksum ? sizeof(enet_uint32) : 0) > peer->mtu)
        return UNSEQUENCED_TOO_LARGE;
    return 0;
}

int xl_enet_send(xl_enet_host *h, size_t id, int channel, int flags, const char *data, size_t length) {
    if (channel < 0 || channel >= 255 || (length && !data) ||
        (flags != 0 && flags != ENET_PACKET_FLAG_RELIABLE &&
         flags != ENET_PACKET_FLAG_UNSEQUENCED && flags != ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT))
        return BAD_ARGUMENT;
    if (length > h->native->maximumPacketSize) return TOO_LARGE;
    if (h->queued_packets >= 65536 || length > h->queue_limit - h->queued_bytes) return QUEUE_FULL;
    ENetPeer *first = id ? lookup(h, id) : h->native->peers;
    if (!first) return STALE;
    ENetPeer *end = id ? first + 1 : first + h->native->peerCount;
    int count = 0;
    for (ENetPeer *p = first; p != end; ++p) {
        if (p->state != ENET_PEER_STATE_CONNECTED) continue;
        int error = fits(p, channel, flags, length);
        if (error) return error;
        ++count;
    }
    if (!count) return id ? NOT_CONNECTED : 0;
    ENetPacket *packet = enet_packet_create(data, length, (enet_uint32)flags);
    if (!packet) return NO_MEMORY;
    packet->userData = h;
    packet->freeCallback = released;
    h->queued_bytes += length;
    ++h->queued_packets;
    for (ENetPeer *p = first; p != end; ++p) {
        if (p->state == ENET_PEER_STATE_CONNECTED && enet_peer_send(p, (enet_uint8)channel, packet) < 0) {
            if (!packet->referenceCount) enet_packet_destroy(packet);
            return SEND_FAILED;
        }
    }
    return count;
}
