#ifndef XLANG_XRUDP_DATAGRAM_H
#define XLANG_XRUDP_DATAGRAM_H

#include "xlang_xrudp.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6RudpDatagramPolicy;

/* @factory and @c_outputs(-1,...) require an exact C int. The result enum
 * carries ordinary data, including BACKPRESSURE, TIMEOUT and TRUNCATED. */
static inline int xl6RudpDatagramAllocationSize(const xrudpdatagramconfig* config, size_t* output)
{
    return xrtRudpDatagramAllocationSize(config, output);
}

static inline int xl6RudpDatagramCreate(const xrudpdatagramconfig* config, xrudpdatagrams** output)
{
    return xrtRudpDatagramCreate(config, output);
}

static inline int xl6RudpDatagramChannelState(const xrudpdatagrams* pool, unsigned int id,
                                            xrudpdatagramchannelstate* output)
{
    return xrtRudpDatagramChannelState(pool, id, output);
}

static inline int xl6RudpDatagramState(const xrudpdatagrams* pool, xrudpdatagramstate* output)
{
    return xrtRudpDatagramState(pool, output);
}

static inline int xl6RudpDatagramWrite(xrudpdatagrams* pool, unsigned int id, const void* data,
                                     size_t size, uint64 now, uint64 deadline, uint64* sequence)
{
    uint64_t value;
    xrudpresult result = xrtRudpDatagramWrite(pool, id, data, size, now, deadline, &value);
    if (result == XRUDP_OK) *sequence = value;
    return result;
}

static inline int xl6RudpDatagramPeekSendInfo(const xrudpdatagrams* pool, xrudpdatagraminfo* info)
{
    xrudpdatagramview view;
    xrudpresult result = xrtRudpDatagramPeekSend(pool, &view);
    if (result == XRUDP_OK) *info = view.Info;
    return result;
}

/* The pool lends Data only until its next mutation. Copy at the language
 * boundary while the caller still holds checked access to the pool. */
static inline int xl6RudpDatagramPeekSend(const xrudpdatagrams* pool, int* status,
                                        xrudpdatagraminfo* info, xbytesview* output)
{
    xrudpdatagramview view;
    *status = xrtRudpDatagramPeekSend(pool, &view);
    if (*status == XRUDP_OK) {
        *info = view.Info;
        *output = (xbytesview){view.Data, view.Info.Size};
    } else {
        *output = (xbytesview){(const uint8_t*)"", 0};
    }
    return 1;
}

static inline int xl6RudpDatagramTrimSend(xrudpdatagrams* pool, unsigned int maximum,
                                        unsigned int* count)
{
    return xrtRudpDatagramTrimSend(pool, maximum, count);
}

static inline int xl6RudpDatagramPeek(const xrudpdatagrams* pool, xrudpdatagraminfo* info)
{
    return xrtRudpDatagramPeek(pool, info);
}

static inline int xl6RudpDatagramRead(xrudpdatagrams* pool, void* output, size_t capacity,
                                    uint64 now, xrudpdatagraminfo* info)
{
    return xrtRudpDatagramRead(pool, output, capacity, now, info);
}

#endif
