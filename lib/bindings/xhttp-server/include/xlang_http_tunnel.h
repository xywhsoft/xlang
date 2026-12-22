#ifndef XLANG_HTTP_TUNNEL_H
#define XLANG_HTTP_TUNNEL_H

#include "xlang_http_service.h"

typedef struct XL6HttpTunnelEvent XL6HttpTunnelEvent;
typedef void (*XL6HttpTunnelHandler)(XL6HttpTunnelEvent*, void*);

/* Submission, handoff and all new-protocol events run on one Worker.
 * Retain a single closure until rejection, failed handoff or physical Close.
 * The HTTP connection is never used after the handoff callback returns. */
typedef struct XL6HttpTunnel {
    XL6HttpTunnelHandler handler;
    void* data;
    XL6HttpServiceOwner owner;
    xnetworker* worker;
    xhttpupgrade transport;
    unsigned depth;
    bool terminal;
    bool tls;
} XL6HttpTunnel;

struct XL6HttpTunnelEvent {
    XL6HttpTunnel* tunnel;
    int kind;
    xnetresult result;
    const xerror* error;
};

int xl6HttpUpgradeReply(xhttpconn*, const xhttpreply*, XL6HttpTunnelHandler, void*, const XL6HttpServiceOwner*);
int xl6HttpUpgradeBytes(xhttpconn*, xbytesview, XL6HttpTunnelHandler, void*, const XL6HttpServiceOwner*);
int xl6HttpUpgradeBody(xhttpconn*, xhttpbody*, XL6HttpTunnelHandler, void*, const XL6HttpServiceOwner*);

int xl6HttpTunnelKind(XL6HttpTunnelEvent*);
int xl6HttpTunnelResult(XL6HttpTunnelEvent*);
bool xl6HttpTunnelTls(XL6HttpTunnelEvent*);
size_t xl6HttpTunnelBuffered(XL6HttpTunnelEvent*);
size_t xl6HttpTunnelAvailable(XL6HttpTunnelEvent*);
bool xl6HttpTunnelError(XL6HttpTunnelEvent*);
int xl6HttpTunnelRead(XL6HttpTunnelEvent*, void*, size_t, size_t*);
int xl6HttpTunnelSend(XL6HttpTunnelEvent*, xbytesview, size_t*);
int xl6HttpTunnelSendBuffer(XL6HttpTunnelEvent*, const void*, size_t, int64, int64, size_t*);
bool xl6HttpTunnelClose(XL6HttpTunnelEvent*);
void xl6HttpTunnelAbort(XL6HttpTunnelEvent*);

#endif
