#ifndef XLANG_XRUDP_STREAM_H
#define XLANG_XRUDP_STREAM_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6RudpReceivePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpTransmitPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RudpMessagePolicy;

/* Preserve every upstream result, including counts on TRUNCATED and MALFORMED.
 * Factories and status tuples require an exact C int. */

static inline int xl6RudpReceiveAllocationSize(unsigned int capacity, size_t* output)
{
    return xrtRudpReceiveAllocationSize(capacity, output);
}

static inline int xl6RudpReceiveCreate(unsigned int capacity, uint64 initialLimit,
                                       xrudpreceive** output)
{
    return xrtRudpReceiveCreate(capacity, initialLimit, output);
}

static inline int xl6RudpReceiveState(const xrudpreceive* stream, xrudpreceivestate* output)
{
    return xrtRudpReceiveState(stream, output);
}

static inline int xl6RudpReceiveCheck(const xrudpreceive* stream, uint64 offset, const void* data,
                                      size_t size, bool fin, xrudpreceivechange* change)
{
    return xrtRudpReceiveCheck(stream, offset, data, size, fin, change);
}

static inline int xl6RudpReceivePush(xrudpreceive* stream, uint64 offset, const void* data,
                                     size_t size, bool fin, xrudpreceivechange* change)
{
    return xrtRudpReceivePush(stream, offset, data, size, fin, change);
}

static inline int xl6RudpReceiveCheckBatch(const xrudpreceiveframe* frames, size_t count,
                                           uint64 credit, xrudpreceivebatchchange* change)
{
    return xrtRudpReceiveCheckBatch(frames, count, credit, change);
}

static inline int xl6RudpReceivePushBatch(const xrudpreceiveframe* frames, size_t count,
                                          uint64 credit, xrudpreceivebatchchange* change)
{
    return xrtRudpReceivePushBatch(frames, count, credit, change);
}

static inline int xl6RudpReceiveRead(xrudpreceive* stream, void* output, size_t capacity,
                                     size_t* count)
{
    return xrtRudpReceiveRead(stream, output, capacity, count);
}

static inline int xl6RudpReceivePeek(const xrudpreceive* stream, uint64 offset, void* output,
                                     size_t capacity, size_t* count)
{
    return xrtRudpReceivePeek(stream, offset, output, capacity, count);
}

static inline int xl6RudpReceiveStop(xrudpreceive* stream, unsigned int reason,
                                     xrudpreceivechange* change)
{
    return xrtRudpReceiveStop(stream, reason, change);
}

static inline int xl6RudpReceiveReset(xrudpreceive* stream, uint64 finalOffset, unsigned int reason,
                                      xrudpreceivechange* change)
{
    return xrtRudpReceiveReset(stream, finalOffset, reason, change);
}

static inline int xl6RudpTransmitAllocationSize(unsigned int capacity, size_t* output)
{
    return xrtRudpTransmitAllocationSize(capacity, output);
}

static inline int xl6RudpTransmitCreate(unsigned int capacity, uint64 peerLimit,
                                        xrudptransmit** output)
{
    return xrtRudpTransmitCreate(capacity, peerLimit, output);
}

static inline int xl6RudpTransmitState(const xrudptransmit* stream, xrudptransmitstate* output)
{
    return xrtRudpTransmitState(stream, output);
}

static inline int xl6RudpTransmitWrite(xrudptransmit* stream, const void* data, size_t size,
                                       size_t* written)
{
    return xrtRudpTransmitWrite(stream, data, size, written);
}

static inline int xl6RudpTransmitPeek(const xrudptransmit* stream, bool probe, void* output,
                                      size_t capacity, xrudptransmitframe* frame)
{
    return xrtRudpTransmitPeek(stream, probe, output, capacity, frame);
}

static inline int xl6RudpTransmitMarkSent(xrudptransmit* stream, uint64 offset, size_t size, bool fin,
                                          xrudptransmitchange* change)
{
    return xrtRudpTransmitMarkSent(stream, offset, size, fin, change);
}

static inline int xl6RudpTransmitResolve(xrudptransmit* stream, uint64 offset, size_t size, bool fin,
                                         bool acknowledged, xrudptransmitchange* change)
{
    return xrtRudpTransmitResolve(stream, offset, size, fin, acknowledged, change);
}

static inline int xl6RudpTransmitCancel(xrudptransmit* stream, xrudptransmitchange* change)
{
    return xrtRudpTransmitCancel(stream, change);
}

static inline int xl6RudpMessageAllocationSize(unsigned int maximum, size_t* output)
{
    return xrtRudpMessageAllocationSize(maximum, output);
}

static inline int xl6RudpMessageCreate(unsigned int maximum, xrudpmessage** output)
{
    return xrtRudpMessageCreate(maximum, output);
}

static inline int xl6RudpMessageState(const xrudpmessage* stream, xrudpmessagestate* output)
{
    return xrtRudpMessageState(stream, output);
}

static inline int xl6RudpMessagePush(xrudpmessage* stream, const void* data, size_t size,
                                     size_t* consumed)
{
    return xrtRudpMessagePush(stream, data, size, consumed);
}

static inline int xl6RudpMessagePeek(const xrudpmessage* stream, size_t* size)
{
    return xrtRudpMessagePeek(stream, size);
}

static inline int xl6RudpMessageRead(xrudpmessage* stream, void* output, size_t capacity,
                                     size_t* size)
{
    return xrtRudpMessageRead(stream, output, capacity, size);
}

#endif
