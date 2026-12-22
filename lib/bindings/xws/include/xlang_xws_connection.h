#ifndef XLANG_XWS_CONNECTION_H
#define XLANG_XWS_CONNECTION_H

#include "xlang_xws.h"
#include <__xl_runtime/xl6_foreign_view.h>

extern const XL6_ForeignViewDescriptorV1 xl6XwsConnectionPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XwsFuturePolicy;
void xl6XwsDropUnpublished(xwsconn*);

typedef struct XL6XwsWriter XL6XwsWriter;
typedef void (*XL6XwsWriteMessage)(ptr, XL6XwsWriter*);
bool xl6XwsWithWriter(xwsconn*, uint8, XL6XwsWriteMessage, ptr);
bool xl6XwsWithCompressedWriter(xwsconn*, uint8, XL6XwsWriteMessage, ptr);
bool xl6XwsWriterFinished(const XL6XwsWriter*);
int xl6XwsWriterWrite(XL6XwsWriter*, xbytesview);
int xl6XwsWriterFinish(XL6XwsWriter*, xbytesview);
int xl6XwsWriterWriteTake(XL6XwsWriter*, xvalue*);
int xl6XwsWriterFinishTake(XL6XwsWriter*, xvalue*);
int xl6XwsSendTake(xwsconn*, uint8, xvalue*);

int xl6XwsSendNet(xwsconn*, uint8, xvalue*, int64, int64, bool);
int xl6XwsSendNetAsync(xwsconn*, uint8, xvalue*, int64, int64, bool, xfuture**);
int xl6XwsWriterWriteNet(XL6XwsWriter*, xvalue*, int64, int64);
int xl6XwsWriterFinishNet(XL6XwsWriter*, xvalue*, int64, int64);

static inline int xl6XwsSendPayload(xwsconn* conn, uint8 opcode, xvalue* value,
        int64 size, int64 offset)
{
    return xl6XwsSendNet(conn, opcode, value, size, offset, false);
}

static inline int xl6XwsSendCompressedPayload(xwsconn* conn, uint8 opcode, xvalue* value,
        int64 size, int64 offset)
{
    return xl6XwsSendNet(conn, opcode, value, size, offset, true);
}

static inline int xl6XwsBinaryPayload(xwsconn* conn, xvalue* value,
        int64 size, int64 offset)
{
    return xl6XwsSendNet(conn, XWS_OPCODE_BINARY, value, size, offset, false);
}

static inline int xl6XwsBinaryCompressedPayload(xwsconn* conn, xvalue* value,
        int64 size, int64 offset)
{
    return xl6XwsSendNet(conn, XWS_OPCODE_BINARY, value, size, offset, true);
}

static inline int xl6XwsSendAsyncPayload(xwsconn* conn, uint8 opcode, xvalue* value,
        int64 size, int64 offset, xfuture** output)
{
    return xl6XwsSendNetAsync(conn, opcode, value, size, offset, false, output);
}

static inline int xl6XwsSendCompressedAsyncPayload(xwsconn* conn, uint8 opcode, xvalue* value,
        int64 size, int64 offset, xfuture** output)
{
    return xl6XwsSendNetAsync(conn, opcode, value, size, offset, true, output);
}

static inline int xl6XwsBinaryAsyncPayload(xwsconn* conn, xvalue* value,
        int64 size, int64 offset, xfuture** output)
{
    return xl6XwsSendNetAsync(conn, XWS_OPCODE_BINARY, value, size, offset, false, output);
}

static inline int xl6XwsBinaryCompressedAsyncPayload(xwsconn* conn, xvalue* value,
        int64 size, int64 offset, xfuture** output)
{
    return xl6XwsSendNetAsync(conn, XWS_OPCODE_BINARY, value, size, offset, true, output);
}

int xl6XwsSendRefAsync(xwsconn* connection, uint8 opcode, xvalue* payload, xfuture** output);
int xl6XwsTextRefAsync(xwsconn* connection, xvalue* payload, xfuture** output);
int xl6XwsBinaryRefAsync(xwsconn* connection, xvalue* payload, xfuture** output);
int xl6XwsSendRef(xwsconn* connection, uint8 opcode, xvalue* payload);
int xl6XwsTextRef(xwsconn* connection, xvalue* payload);
int xl6XwsBinaryRef(xwsconn* connection, xvalue* payload);
int xl6XwsWriterWriteRef(XL6XwsWriter* writer, xvalue* payload);
int xl6XwsWriterFinishRef(XL6XwsWriter* writer, xvalue* payload);

static inline uint32 xl6XwsState(const xwsconn* connection) { return xrtWsConnState(connection); }
static inline uint32 xl6XwsRole(const xwsconn* connection) { return xrtWsConnRole(connection); }
static inline int xl6XwsFutureState(const xfuture* future) { return xrtFutureState(future); }
static inline int xl6XwsFutureWait(xfuture* future, int64 timeout) { return xrtFutureWaitFor(future, timeout); }
#define xl6XwsFutureDrop xrtFutureDestroy
#define xl6XwsFutureCancel xrtFutureCancel
#define xl6XwsCallbackState xl6XwsState
#define xl6XwsCallbackRole xl6XwsRole
#define xl6XwsCallbackAbort xrtWsConnAbort

static inline bool xl6XwsRaiseError(const xerror* error)
{
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline bool xl6XwsRaiseConnectionError(const xwsconn* connection)
{
    return xl6XwsRaiseError(xrtWsConnError(connection));
}

static inline bool xl6XwsRaiseFutureError(const xfuture* future)
{
    return xl6XwsRaiseError(xrtFutureError(future));
}

static inline int xl6XwsText(xwsconn* connection, xstrview text)
{
    return xrtWsConnText(connection, text);
}

static inline int xl6XwsBinary(xwsconn* connection, xbytesview data)
{
    return xrtWsConnBinary(connection, data);
}

static inline int xl6XwsWaitAsync(xwsconn* connection, xwsconnwait condition, xfuture** output)
{
    *output = xrtWsConnWaitAsync(connection, condition);
    return *output ? 0 : -1;
}

static inline int xl6XwsTextAsync(xwsconn* connection, xstrview text, xfuture** output)
{
    *output = xrtWsConnTextAsync(connection, text);
    return *output ? 0 : -1;
}

static inline int xl6XwsBinaryAsync(xwsconn* connection, xbytesview data, xfuture** output)
{
    *output = xrtWsConnBinaryAsync(connection, data);
    return *output ? 0 : -1;
}

static inline int xl6XwsCloseAsync(xwsconn* connection, uint16 code, xstrview reason, xfuture** output)
{
    *output = xrtWsConnCloseAsync(connection, code, reason);
    return *output ? 0 : -1;
}

static inline xbytesview xl6XwsMessageBytes(const xbytesview* data) { return *data; }
static inline xstrview xl6XwsCloseReason(const xwsconnclose* close) { return close->Reason; }

#endif
