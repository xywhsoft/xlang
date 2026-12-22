#ifndef XLANG_XWS_FRAMES_H
#define XLANG_XWS_FRAMES_H

#include "xlang_xws_connection.h"

static inline int xl6XwsRetain(xwsconn* connection, xwsconn** output)
{
    *output = xrtWsConnRef(connection);
    return *output ? 0 : -1;
}

#define xl6XwsCallbackRetain xl6XwsRetain
#define xl6XwsCallbackPause xrtWsConnPause

typedef struct XL6XwsCompression {
    bool Enabled;
    xwsdeflate Negotiated;
} XL6XwsCompression;

static inline void xl6XwsCompressionInfo(const xwsconn* connection, XL6XwsCompression* output)
{
    *output = (XL6XwsCompression){0};
    output->Enabled = xrtWsConnDeflate(connection, &output->Negotiated);
}

typedef bool (*XL6XwsWorkerVisit)(const xnetworker*, void*);
typedef bool (*XL6XwsTcpVisit)(const xnetstream*, void*);
typedef bool (*XL6XwsTlsVisit)(const xtlsstream*, void*);
typedef bool (*XL6XwsCloseVisit)(const xwsconnclose*, void*);

static inline bool xl6XwsVisitWorker(const xwsconn* connection, XL6XwsWorkerVisit visit, void* data)
{
    /* Conn keeps the Worker address after detach. Only expose it while
     * a live transport reference still protects the owning engine. */
    if (xrtWsConnState(connection) == XWS_CONN_CLOSED) return false;
    xnetstream* tcp = xrtWsConnTcpRef(connection);
    xtlsstream* tls = tcp ? NULL : xrtWsConnTlsRef(connection);
    if (!tcp && !tls) return false;
    const xnetworker* worker = xrtWsConnWorker(connection);
    bool ok = worker && visit(worker, data);
    if (tcp) xrtNetStreamDestroy(tcp);
    if (tls) xrtTlsStreamDestroy(tls);
    return ok;
}

/* Only the reason string in xwsconnclose points into the connection. */
typedef struct XL6XwsCloseStatus {
    uint32 Flags;
    xnetresult Transport;
    uint16 LocalCode;
    uint16 RemoteCode;
} XL6XwsCloseStatus;

static inline int xl6XwsCloseStatus(const xwsconn* connection, XL6XwsCloseStatus* output)
{
    xwsconnclose info;
    if (!xrtWsConnCloseInfo(connection, &info)) return -1;
    *output = (XL6XwsCloseStatus){info.Flags, info.Transport, info.LocalCode, info.RemoteCode};
    return 0;
}

#define xl6XwsCallbackCloseStatus xl6XwsCloseStatus

static inline bool xl6XwsVisitClose(const xwsconn* connection, XL6XwsCloseVisit visit, void* data)
{
    xwsconnclose close;
    return xrtWsConnCloseInfo(connection, &close) && visit(&close, data);
}

/* A user callback can abort or close the connection through another handle.
 * Keep the transport alive independently for the duration of the visit. */
static inline bool xl6XwsVisitTcp(const xwsconn* connection, XL6XwsTcpVisit visit, void* data)
{
    xnetstream* stream = xrtWsConnTcpRef(connection);
    if (!stream) return false;
    bool ok = visit(stream, data);
    xrtNetStreamDestroy(stream);
    return ok;
}

static inline bool xl6XwsVisitTls(const xwsconn* connection, XL6XwsTlsVisit visit, void* data)
{
    xtlsstream* stream = xrtWsConnTlsRef(connection);
    if (!stream) return false;
    bool ok = visit(stream, data);
    xrtTlsStreamDestroy(stream);
    return ok;
}

/* The unretained transport accessors are Worker-only. */
static inline bool xl6XwsCallbackHasTcp(const xwsconn* connection)
{
    return xrtWsConnTcp(connection) != NULL;
}

static inline bool xl6XwsCallbackHasTls(const xwsconn* connection)
{
    return xrtWsConnTls(connection) != NULL;
}

static inline int xl6XwsSend(xwsconn* connection, uint8 opcode, xbytesview payload)
{
    return xrtWsConnSend(connection, opcode, payload);
}

static inline int xl6XwsSendAsync(xwsconn* connection, uint8 opcode, xbytesview payload, xfuture** output)
{
    *output = xrtWsConnSendAsync(connection, opcode, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsSendCompressed(xwsconn* connection, uint8 opcode, xbytesview payload)
{
    return xrtWsConnSendCompressed(connection, opcode, payload);
}

static inline int xl6XwsSendCompressedAsync(xwsconn* connection, uint8 opcode, xbytesview payload, xfuture** output)
{
    *output = xrtWsConnSendCompressedAsync(connection, opcode, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsTextCompressed(xwsconn* connection, xstrview payload)
{
    return xrtWsConnTextCompressed(connection, payload);
}

static inline int xl6XwsTextCompressedAsync(xwsconn* connection, xstrview payload, xfuture** output)
{
    *output = xrtWsConnTextCompressedAsync(connection, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsBinaryCompressed(xwsconn* connection, xbytesview payload)
{
    return xrtWsConnBinaryCompressed(connection, payload);
}

static inline int xl6XwsBinaryCompressedAsync(xwsconn* connection, xbytesview payload, xfuture** output)
{
    *output = xrtWsConnBinaryCompressedAsync(connection, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsPing(xwsconn* connection, xbytesview payload)
{
    return xrtWsConnPing(connection, payload);
}

static inline int xl6XwsPingAsync(xwsconn* connection, xbytesview payload, xfuture** output)
{
    *output = xrtWsConnPingAsync(connection, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsPong(xwsconn* connection, xbytesview payload)
{
    return xrtWsConnPong(connection, payload);
}

static inline int xl6XwsPongAsync(xwsconn* connection, xbytesview payload, xfuture** output)
{
    *output = xrtWsConnPongAsync(connection, payload);
    return *output ? 0 : -1;
}

static inline int xl6XwsClose(xwsconn* connection, uint16 code, xstrview reason)
{
    return xrtWsConnClose(connection, code, reason);
}

bool xl6XwsWithTextWriter(xwsconn*, XL6XwsWriteMessage, ptr);
bool xl6XwsWithBinaryWriter(xwsconn*, XL6XwsWriteMessage, ptr);
bool xl6XwsWithTextCompressedWriter(xwsconn*, XL6XwsWriteMessage, ptr);
bool xl6XwsWithBinaryCompressedWriter(xwsconn*, XL6XwsWriteMessage, ptr);
int xl6XwsTextTake(xwsconn*, xvalue*);
int xl6XwsBinaryTake(xwsconn*, xvalue*);

#endif
