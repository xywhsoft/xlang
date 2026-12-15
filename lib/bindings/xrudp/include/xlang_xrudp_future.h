#ifndef XLANG_XRUDP_FUTURE_H
#define XLANG_XRUDP_FUTURE_H

#include "xlang_xrudp_endpoint.h"
#include <string.h>

/* Distinguish local XRUDP handle types at declaration time while retaining
 * the original XRT signature and direct call in generated C. */
#define xl6RudpFutureDrop xrtFutureDestroy

typedef struct XL6RudpOperation {
    unsigned int Kind;
    unsigned int Stream;
    unsigned int Channel;
    unsigned int Reason;
    size_t Capacity;
    unsigned int TimeoutMs;
    unsigned int DrainTimeoutMs;
    uint64 DatagramLifetimeUs;
    xrudpstreamconfig StreamConfig;
    xrudpdatagramchannel ChannelConfig;
} XL6RudpOperation;

typedef struct XL6RudpOperationResult {
    unsigned int Result;
    unsigned int Stream;
    size_t Size;
    xrudpdatagraminfo Datagram;
    uint64 Sequence;
    bool HasData;
    bool HasError;
    unsigned int ErrorKind;
    int ErrorCode;
} XL6RudpOperationResult;

extern const XL6_ForeignViewDescriptorV1 xl6RudpFuturePolicy;

static inline void xl6RudpOperationInit(XL6RudpOperation* op)
{
    xrudpoperation defaults;
    xrtRudpOperationInit(&defaults);
    op->Kind = defaults.Kind;
    op->Stream = defaults.Stream;
    op->Channel = defaults.Channel;
    op->Reason = defaults.Reason;
    op->Capacity = defaults.Capacity;
    op->TimeoutMs = defaults.TimeoutMs;
    op->DrainTimeoutMs = defaults.DrainTimeoutMs;
    op->DatagramLifetimeUs = defaults.DatagramLifetimeUs;
    op->StreamConfig = defaults.StreamConfig;
    op->ChannelConfig = defaults.ChannelConfig;
}

static inline int xl6RudpEndpointAsyncState(const xrudpendpoint* e, xrudpasyncstate* state)
{
    return xrtRudpEndpointAsyncState(e, state);
}

static inline int xl6RudpPeerSubmitAsync(xrudppeer* peer, const XL6RudpOperation* op,
                                        const void* data, size_t size, xfuture** output)
{
    xrudpoperation request = {0};
    request.Kind = (xrudpoperationkind)op->Kind;
    request.Stream = op->Stream;
    request.Channel = op->Channel;
    request.Reason = op->Reason;
    request.Capacity = op->Capacity;
    request.TimeoutMs = op->TimeoutMs;
    request.DrainTimeoutMs = op->DrainTimeoutMs;
    request.DatagramLifetimeUs = op->DatagramLifetimeUs;
    request.StreamConfig = op->StreamConfig;
    request.ChannelConfig = op->ChannelConfig;
    request.Data = data;
    request.Size = size;
    *output = xrtRudpPeerSubmitAsync(peer, &request);
    return *output ? 0 : -1;
}

static inline int xl6RudpFutureRef(xfuture* future, xfuture** output)
{
    *output = xrtFutureRef(future);
    return *output ? 0 : -1;
}

/* State is monotonic. Access the immutable result only after publication.
 * A protocol error (including TRUNCATED) can have a size but no payload. */
static inline int xl6RudpFuturePoll(const xfuture* future, XL6RudpOperationResult* out)
{
    *out = (XL6RudpOperationResult){0};
    xfuturestate state = xrtFutureState(future);
    if (state != XFUTURE_RESOLVED) return (int)state;
    const xrudpoperationresult* result = xrtFutureValue(future);
    out->Result = result->Result;
    out->Stream = result->Stream;
    out->Size = result->Size;
    out->Datagram = result->Datagram;
    out->Sequence = result->Sequence;
    out->HasData = result->Data != NULL;
    if (result->Error) {
        out->HasError = true;
        out->ErrorKind = xrtErrorKind(result->Error);
        out->ErrorCode = xrtErrorCode(result->Error);
    }
    return (int)state;
}

static inline xbytesview xl6RudpFutureData(const xfuture* future)
{
    const xrudpoperationresult* result = xrtFutureValue(future);
    if (!result || !result->Data) return (xbytesview){0};
    return (xbytesview){result->Data, result->Size};
}

static inline bool xl6RudpFutureCopyTo(const xfuture* future, void* data, size_t capacity)
{
    xbytesview view = xl6RudpFutureData(future);
    if (!view.Data || view.Size > capacity) return false;
    if (view.Size) memcpy(data, view.Data, view.Size);
    return true;
}

static inline const xerror* xl6RudpFutureError(const xfuture* future)
{
    const xrudpoperationresult* result = xrtFutureValue(future);
    return result ? result->Error : xrtFutureError(future);
}

static inline xstrview xl6RudpFutureDomain(const xfuture* future)
{
    const xerror* error = xl6RudpFutureError(future);
    return error ? xrtErrorDomainView(error) : (xstrview){0};
}

static inline xstrview xl6RudpFutureOperation(const xfuture* future)
{
    const xerror* error = xl6RudpFutureError(future);
    return error ? xrtErrorOperationView(error) : (xstrview){0};
}

static inline xstrview xl6RudpFutureMessage(const xfuture* future)
{
    const xerror* error = xl6RudpFutureError(future);
    return error ? xrtErrorMessageView(error) : (xstrview){0};
}

#endif
