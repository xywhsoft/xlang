#ifndef XLANG_XRUDP_WIRE_H
#define XLANG_XRUDP_WIRE_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* ConnectionId is opaque. Each word represents eight consecutive octets,
 * most significant octet first, on either host byte order. */
typedef struct XL6RudpHeader {
    unsigned int Type;
    unsigned short PayloadSize;
    unsigned int KeyEpoch;
    uint64 ConnectionHigh, ConnectionLow, PacketNumber;
} XL6RudpHeader;

typedef struct XL6RudpPacket {
    XL6RudpHeader Header;
    size_t PayloadOffset;
} XL6RudpPacket;

typedef struct XL6RudpFrame {
    unsigned int Type;
    unsigned char Flags;
    unsigned short Size;
    size_t DataOffset, Next;
} XL6RudpFrame;

int xl6RudpPacketDecode(const void*, size_t, XL6RudpPacket*);
int xl6RudpPacketEncode(void*, size_t, size_t*, const XL6RudpHeader*, const void*, size_t);
int xl6RudpFrameNext(const void*, size_t, size_t, XL6RudpFrame*);
int xl6RudpSlice(xbytesview, size_t, size_t, xbytesview*);

static inline int xl6RudpFrameAppend(void* output, size_t capacity, size_t* written,
                                    unsigned int type, unsigned char flags,
                                    const void* body, size_t size, size_t offset)
{
    if (offset > capacity) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xrtRudpFrameAppend(output ? (unsigned char*)output + offset : NULL,
                              capacity - offset, written, (xrudpframetype)type, flags, body, size);
}

/* A single writable span permits the overlap supported by the native codec.
 * Check ranges before forming an interior pointer, even for empty bodies. */
static inline int xl6RudpPacketEncodeInPlace(void* output, size_t capacity, size_t* written,
                                            const XL6RudpHeader* header, size_t offset)
{
    if (!output || offset > capacity || header->PayloadSize > capacity - offset) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xl6RudpPacketEncode(output, capacity, written, header,
                               (const unsigned char*)output + offset, header->PayloadSize);
}

static inline int xl6RudpFrameAppendInPlace(void* output, size_t capacity, size_t* written,
                                           unsigned int type, unsigned char flags,
                                           size_t start, size_t size, size_t offset)
{
    if (!output || start > capacity || size > capacity - start) {
        *written = 0;
        return XRUDP_ARGUMENT;
    }
    return xl6RudpFrameAppend(output, capacity, written, type, flags,
                              (const unsigned char*)output + start, size, offset);
}

static inline int xl6RudpFramesValidate(const void* input, size_t size, size_t* count)
{
    return xrtRudpFramesValidate(input, size, count);
}

extern const XL6_ForeignViewDescriptorV1 xl6RudpReplayPolicy;
/* The initializer is also a reset. Each spelling has one lifetime contract. */
#define xl6RudpReplayInit xrtRudpReplayInit
#define xl6RudpReplayReset xrtRudpReplayInit
int xl6RudpReplayWord(const xrudpreplay*, size_t, uint64*);

static inline uint64 xl6RudpReplayLargest(const xrudpreplay* window)
{
    return window->Largest;
}

#endif
