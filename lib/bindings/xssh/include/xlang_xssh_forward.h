#ifndef XLANG_XSSH_FORWARD_H
#define XLANG_XSSH_FORWARD_H

#include "xlang_xssh_messages.h"

typedef struct XL6SshTcpipForward {
    XL6SshRange Address;
    uint32 Port;
} XL6SshTcpipForward;

typedef struct XL6SshTcpipOpen {
    uint32 Sender;
    uint32 Window;
    uint32 MaxPacket;
    XL6SshRange Host;
    uint32 Port;
    XL6SshRange Originator;
    uint32 OriginatorPort;
} XL6SshTcpipOpen;

static inline int xl6SshTcpipForwardWrite(void* output, size_t capacity,
    xbytesview address, uint32 port, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshTcpipForwardWrite(&writer, address, port);
    *next = writer.Size;
    return status;
}

static inline int xl6SshTcpipForwardRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshTcpipForward* result)
{
    xbytesview payload;
    *result = (XL6SshTcpipForward){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshglobalrequest envelope;
    xsshtcpipforward value;
    int status = xrtSshGlobalRequestRead(payload, &envelope);
    if (status != XSSH_OK) return status;
    status = xrtSshTcpipForwardRead(&envelope, &value);
    if (status != XSSH_OK) return status;
    result->Address = xl6SshMessageRange(input, value.Address.Data, value.Address.Size);
    result->Port = value.Port;
    return XSSH_OK;
}

static inline int xl6SshTcpipForwardReadAll(const void* input, size_t length, XL6SshTcpipForward* result)
{
    return xl6SshTcpipForwardRead(input, length, NULL, result);
}

static inline int xl6SshTcpipForwardCancelWrite(void* output, size_t capacity,
    xbytesview address, uint32 port, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshTcpipForwardCancelWrite(&writer, address, port);
    *next = writer.Size;
    return status;
}

static inline int xl6SshTcpipForwardCancelRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshTcpipForward* result)
{
    xbytesview payload;
    *result = (XL6SshTcpipForward){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshglobalrequest envelope;
    xsshtcpipforward value;
    int status = xrtSshGlobalRequestRead(payload, &envelope);
    if (status != XSSH_OK) return status;
    status = xrtSshTcpipForwardCancelRead(&envelope, &value);
    if (status != XSSH_OK) return status;
    result->Address = xl6SshMessageRange(input, value.Address.Data, value.Address.Size);
    result->Port = value.Port;
    return XSSH_OK;
}

static inline int xl6SshTcpipForwardCancelReadAll(const void* input, size_t length, XL6SshTcpipForward* result)
{
    return xl6SshTcpipForwardCancelRead(input, length, NULL, result);
}

static inline int xl6SshTcpipForwardSuccessWrite(void* output, size_t capacity,
    uint32 port, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshTcpipForwardSuccessWrite(&writer, port);
    *next = writer.Size;
    return status;
}

static inline int xl6SshTcpipForwardSuccessRead(const void* input, size_t length,
    const XL6SshRange* range, uint32* result)
{
    xbytesview payload;
    *result = (uint32){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    return xrtSshTcpipForwardSuccessRead(payload, result);
}

static inline int xl6SshTcpipForwardSuccessReadAll(const void* input, size_t length, uint32* result)
{
    return xl6SshTcpipForwardSuccessRead(input, length, NULL, result);
}

static inline int xl6SshDirectTcpipOpenWrite(void* output, size_t capacity,
    uint32 sender, uint32 window, uint32 maxPacket, xbytesview host, uint32 port, xbytesview originator, uint32 originatorPort, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshDirectTcpipOpenWrite(&writer, sender, window, maxPacket, host, port, originator, originatorPort);
    *next = writer.Size;
    return status;
}

static inline int xl6SshDirectTcpipOpenRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshTcpipOpen* result)
{
    xbytesview payload;
    *result = (XL6SshTcpipOpen){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelopen envelope;
    xsshtcpipopen value;
    int status = xrtSshChannelOpenRead(payload, &envelope);
    if (status != XSSH_OK) return status;
    status = xrtSshDirectTcpipOpenRead(&envelope, &value);
    if (status != XSSH_OK) return status;
    result->Sender = envelope.Sender;
    result->Window = envelope.Window;
    result->MaxPacket = envelope.MaxPacket;
    result->Host = xl6SshMessageRange(input, value.Host.Data, value.Host.Size);
    result->Port = value.Port;
    result->Originator = xl6SshMessageRange(input, value.Originator.Data, value.Originator.Size);
    result->OriginatorPort = value.OriginatorPort;
    return XSSH_OK;
}

static inline int xl6SshDirectTcpipOpenReadAll(const void* input, size_t length, XL6SshTcpipOpen* result)
{
    return xl6SshDirectTcpipOpenRead(input, length, NULL, result);
}

static inline int xl6SshForwardedTcpipOpenWrite(void* output, size_t capacity,
    uint32 sender, uint32 window, uint32 maxPacket, xbytesview host, uint32 port, xbytesview originator, uint32 originatorPort, size_t size, size_t* next)
{
    xsshwriter writer = {output, capacity, size};
    int status = xrtSshForwardedTcpipOpenWrite(&writer, sender, window, maxPacket, host, port, originator, originatorPort);
    *next = writer.Size;
    return status;
}

static inline int xl6SshForwardedTcpipOpenRead(const void* input, size_t length,
    const XL6SshRange* range, XL6SshTcpipOpen* result)
{
    xbytesview payload;
    *result = (XL6SshTcpipOpen){0};
    if (!xl6SshMessagePayload(input, length, range, &payload)) return XSSH_ERROR_ARGUMENT;
    xsshchannelopen envelope;
    xsshtcpipopen value;
    int status = xrtSshChannelOpenRead(payload, &envelope);
    if (status != XSSH_OK) return status;
    status = xrtSshForwardedTcpipOpenRead(&envelope, &value);
    if (status != XSSH_OK) return status;
    result->Sender = envelope.Sender;
    result->Window = envelope.Window;
    result->MaxPacket = envelope.MaxPacket;
    result->Host = xl6SshMessageRange(input, value.Host.Data, value.Host.Size);
    result->Port = value.Port;
    result->Originator = xl6SshMessageRange(input, value.Originator.Data, value.Originator.Size);
    result->OriginatorPort = value.OriginatorPort;
    return XSSH_OK;
}

static inline int xl6SshForwardedTcpipOpenReadAll(const void* input, size_t length, XL6SshTcpipOpen* result)
{
    return xl6SshForwardedTcpipOpenRead(input, length, NULL, result);
}

#endif
