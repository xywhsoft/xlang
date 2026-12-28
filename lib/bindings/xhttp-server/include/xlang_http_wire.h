#ifndef XLANG_HTTP_WIRE_H
#define XLANG_HTTP_WIRE_H

#include "xlang_http_service.h"

/* Package-local XLIR identities with the original XRT layout. */
typedef xnetaddr XL6HttpServerAddress;
typedef xnetworkerstats XL6HttpServerWorkerStats;

static inline const xnetworker* xl6HttpWorker(const xhttpconn* connection)
{
    return xrtHttpConnWorker(connection);
}

static inline const xnetstream* xl6HttpTcp(xhttpconn* connection)
{
    return xrtHttpConnTcp(connection);
}

static inline int xl6HttpWorkerStats(const xnetworker* worker, xnetworkerstats* output)
{
    return xrtNetWorkerStats(worker, output) ? 0 : -1;
}

static inline int xl6HttpTcpStats(const xnetstream* stream, xnetstreamstats* output)
{
    return xrtNetStreamStats(stream, output) ? 0 : -1;
}

static inline int xl6HttpConnectionWorkerStats(const xhttpconn* connection, xnetworkerstats* output)
{
    return xl6HttpWorkerStats(xrtHttpConnWorker(connection), output);
}

static inline int xl6HttpConnectionTcpStats(xhttpconn* connection, xnetstreamstats* output)
{
    const xnetstream* stream = xrtHttpConnTcp(connection);
    if (!stream) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    return xl6HttpTcpStats(stream, output);
}

static inline int xl6HttpTcpLocal(const xnetstream* stream, xnetaddr* output)
{
    return xrtNetStreamLocal(stream, output) ? 0 : -1;
}

static inline int xl6HttpTcpRemote(const xnetstream* stream, xnetaddr* output)
{
    return xrtNetStreamRemote(stream, output) ? 0 : -1;
}

extern const XL6_ForeignViewDescriptorV1 xl6HttpNetworkRefPolicy;

static inline int xl6HttpRetainNetwork(xhttpserver* server, xnetserver** output)
{
    *output = xrtHttpServerNetwork(server);
    return *output ? 0 : -1;
}

static inline int xl6HttpNetworkRetain(xnetserver* network, xnetserver** output)
{
    *output = xrtNetServerRef(network);
    return *output ? 0 : -1;
}

static inline int xl6HttpNetworkAddress(const xnetserver* network, size_t index, xnetaddr* output)
{
    return xrtNetServerLocal(network, index, output) ? 0 : -1;
}

static inline int xl6HttpNetworkStats(const xnetserver* network, xnetserverstats* output)
{
    return xrtNetServerStats(network, output) ? 0 : -1;
}

static inline int xl6HttpCurrentNetworkStats(xhttpserver* server, xnetserverstats* output)
{
    xnetserver* network = xrtHttpServerNetwork(server);
    if (!network) return -1;
    int status = xl6HttpNetworkStats(network, output);
    xrtNetServerDestroy(network);
    return status;
}

typedef bool (*XL6HttpVisitNetwork)(const xnetserver*, void*);
typedef bool (*XL6HttpVisitAddress)(const xnetaddr*, void*);

static inline bool xl6HttpVisitNetwork(xhttpserver* service, XL6HttpVisitNetwork visit, void* data)
{
    xnetserver* network = xrtHttpServerNetwork(service);
    if (!network) return false;
    bool ok = visit(network, data);
    xerror* cause = xrtTakeError();
    xrtNetServerDestroy(network);
    if (cause) xrtSetErrorTake(cause);
    return ok;
}

static inline int xl6HttpListenerAddress(const xhttpserver* server, size_t index, xnetaddr* output)
{
    return xrtHttpServerLocal(server, index, output) ? 0 : -1;
}

static inline int xl6HttpLocalAddress(const xhttpconn* connection, xnetaddr* output)
{
    return xrtHttpConnLocal(connection, output) ? 0 : -1;
}

static inline int xl6HttpRemoteAddress(const xhttpconn* connection, xnetaddr* output)
{
    return xrtHttpConnRemote(connection, output) ? 0 : -1;
}

static inline bool xl6HttpVisitListener(const xhttpserver* service, size_t endpoint,
    XL6HttpVisitAddress visit, void* data)
{
    xnetaddr address;
    return xrtHttpServerLocal(service, endpoint, &address) && visit(&address, data);
}

static inline bool xl6HttpVisitLocal(const xhttpconn* connection, XL6HttpVisitAddress visit, void* data)
{
    xnetaddr address;
    return xrtHttpConnLocal(connection, &address) && visit(&address, data);
}

static inline bool xl6HttpVisitRemote(const xhttpconn* connection, XL6HttpVisitAddress visit, void* data)
{
    xnetaddr address;
    return xrtHttpConnRemote(connection, &address) && visit(&address, data);
}

static inline xbytesview xl6HttpAddressBytes(const xnetaddr* address)
{
    return (xbytesview){address->Address, address->Family == XNET_FAMILY_IPV4 ? 4 : 16};
}

static inline bool xl6HttpRaiseConnectionError(const xhttpconn* connection)
{
    const xerror* error = xrtHttpConnError(connection);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

typedef struct XL6HttpConnectionStatus {
    size_t Endpoint;
    unsigned State;
    bool Secure;
    bool Present;
} XL6HttpConnectionStatus;

typedef struct XL6HttpConnectionSlot XL6HttpConnectionSlot;
void xl6HttpSlotStatus(const XL6HttpConnectionSlot*, XL6HttpConnectionStatus*);
extern const XL6_ForeignViewDescriptorV1 xl6HttpConnectionSlotPolicy;
int xl6HttpConnectionSlotOpen(XL6HttpConnectionSlot**);
void xl6HttpConnectionSlotDrop(XL6HttpConnectionSlot*);
bool xl6HttpSlotPaused(const XL6HttpConnectionSlot*);
bool xl6HttpSlotResume(const XL6HttpConnectionSlot*);
bool xl6HttpSlotCloseConnection(const XL6HttpConnectionSlot*);
bool xl6HttpSlotAbortConnection(const XL6HttpConnectionSlot*);
extern const XL6_ForeignViewDescriptorV1 xl6HttpConnectionRefPolicy;
int xl6HttpSlotRetain(const XL6HttpConnectionSlot*, xhttpconn**);

static inline int xl6HttpConnectionRetain(xhttpconn* connection, xhttpconn** output)
{
    *output = xrtHttpConnRef(connection);
    return *output ? 0 : -1;
}

bool xl6HttpConnectionCapture(xhttpconn*, XL6HttpConnectionSlot*);
typedef bool (*XL6HttpVisitConnection)(const xhttpconn*, void*);
bool xl6HttpConnectionVisit(const XL6HttpConnectionSlot*, XL6HttpVisitConnection, void*);

static inline int xl6HttpInform(xhttpconn* connection, xhttpreply* reply)
{
    return xrtHttpConnInform(connection, reply);
}

static inline int xl6HttpReplyBody(xhttpconn* connection, uint16 status, xstrview type, xhttpbody* body)
{
    return xrtHttpConnReplyBody(connection, status, type, body);
}

static inline int xl6HttpRawCopy(xhttpconn* connection, xbytesview wire, uint32 flags)
{
    return xrtHttpConnRespondRaw(connection, wire, flags);
}

static inline int xl6HttpRawBody(xhttpconn* connection, xhttpbody* body, uint32 flags)
{
    return xrtHttpConnRespondRawBody(connection, body, flags);
}

int xl6HttpRawNet(xhttpconn*, xvalue*, uint32, int64, int64);
int xl6HttpRawRef(xhttpconn*, xvalue*, uint32);
int xl6HttpRawRange(xhttpconn*, xvalue*, int64, int64, uint32);
int xl6HttpRawParts(xhttpconn*, xvalue*, xvalue*, int64, int64, uint32);
int xl6HttpRawRefs(xhttpconn*, const xvalue*, uint32);
int xl6HttpRawTake(xhttpconn*, xvalue*, uint32);

static inline int xl6HttpSseEvent(xhttpbodystream* stream, const xhttpsseevent* event)
{
    return xrtHttpSseSendEvent(stream, event);
}

static inline int xl6HttpSseComment(xhttpbodystream* stream, xstrview comment)
{
    return xrtHttpSseSendComment(stream, comment);
}

#endif
