#include "xlang_http_tunnel.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <__xl_runtime/xl6_foreign_resource.h>

int xl6HttpTunnelKind(XL6HttpTunnelEvent* event) { return event->kind; }
int xl6HttpTunnelResult(XL6HttpTunnelEvent* event) { return event->result; }
bool xl6HttpTunnelTls(XL6HttpTunnelEvent* event) { return event->tunnel->tls; }
size_t xl6HttpTunnelBuffered(XL6HttpTunnelEvent* event) { return event->tunnel->transport.Buffered; }

bool xl6HttpTunnelError(XL6HttpTunnelEvent* event)
{
    if (event->error) xrtSetError(event->error);
    else if (event->result != XNET_RESULT_OK) xrtSetErrorKind(XERR_IO);
    else return true;
    return false;
}

static xhttpupgrade* liveTransport(XL6HttpTunnelEvent* event)
{
    XL6HttpTunnel* state = event->tunnel;
    if (state->terminal || (!state->transport.Tcp && !state->transport.Tls)) return NULL;
    return &state->transport;
}

size_t xl6HttpTunnelAvailable(XL6HttpTunnelEvent* event)
{
    xhttpupgrade* wire = liveTransport(event);
    if (!wire) return 0;
    return wire->Tls ? xrtTlsStreamAvailable(wire->Tls) : xrtNetStreamAvailable(wire->Tcp);
}

static int netResult(xtlsresult code)
{
    switch (code) {
        case XTLS_OK: return XNET_RESULT_OK;
        case XTLS_CLOSED: return XNET_RESULT_CLOSED;
        case XTLS_AGAIN: return XNET_RESULT_AGAIN;
        default: return XNET_RESULT_ERROR;
    }
}

int xl6HttpTunnelRead(XL6HttpTunnelEvent* event, void* output, size_t size, size_t* count)
{
    *count = 0;
    xhttpupgrade* wire = liveTransport(event);
    if (!wire) return XNET_RESULT_CLOSED;
    if (!output || !size) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return XNET_RESULT_ERROR;
    }
    if (wire->Tls) return netResult(xrtTlsStreamRead(wire->Tls, output, size, count));
    *count = xrtNetStreamRead(wire->Tcp, output, size);
    return *count ? XNET_RESULT_OK : XNET_RESULT_AGAIN;
}

int xl6HttpTunnelSend(XL6HttpTunnelEvent* event, xbytesview bytes, size_t* written)
{
    *written = 0;
    xhttpupgrade* wire = liveTransport(event);
    if (!wire) return XNET_RESULT_CLOSED;
    if (wire->Tls) return netResult(xrtTlsStreamSend(wire->Tls, bytes.Data, bytes.Size, written));
    int result = xrtNetStreamSend(wire->Tcp, bytes.Data, bytes.Size);
    if (result == XNET_RESULT_OK) *written = bytes.Size;
    return result;
}

/* The Buffer borrow lasts through this call only. TCP copies the selected
 * bytes and TLS consumes a prefix before returning the accepted count. */
int xl6HttpTunnelSendBuffer(XL6HttpTunnelEvent* event, const void* data, size_t length,
    int64 size, int64 offset, size_t* written)
{
    if (offset < 0 || (uint64)offset > length || size < -1) {
        *written = 0;
        xrtSetErrorKind(XERR_RANGE);
        return XNET_RESULT_ERROR;
    }
    xbytesview view = {(cbytes)data, length - (size_t)offset};
    if (offset) view.Data += (size_t)offset;
    if (size >= 0 && (uint64)size < view.Size) view.Size = (size_t)size;
    return xl6HttpTunnelSend(event, view, written);
}

bool xl6HttpTunnelClose(XL6HttpTunnelEvent* event)
{
    xhttpupgrade* wire = liveTransport(event);
    if (!wire) return false;
    return wire->Tls ? xrtTlsStreamClose(wire->Tls) : xrtNetStreamClose(wire->Tcp);
}

void xl6HttpTunnelAbort(XL6HttpTunnelEvent* event)
{
    xhttpupgrade* wire = liveTransport(event);
    if (wire) xrtHttpUpgradeAbort(wire);
}

static void dropTunnel(XL6HttpTunnel* state)
{
    if (state->transport.Tcp) xrtNetStreamDestroy(state->transport.Tcp);
    if (state->transport.Tls) xrtTlsStreamDestroy(state->transport.Tls);
    (void)state->owner.Drop(state->owner.reference.Data);
    xrtFree(state);
}

static void dispatch(XL6HttpTunnel* state, int kind, xnetresult code, const xerror* error)
{
    if (state->terminal) return;
    if (kind == HTTP_TUNNEL_CLOSE || kind == HTTP_TUNNEL_FAILED) state->terminal = true;
    ++state->depth;
    XL6HttpTunnelEvent event = {state, kind, code, error};
    xl6_error_scope scope = {0};
    xl6_error_result result;
    if (xl6ErrorScopeBegin(&scope)) {
        state->handler(&event, state->data);
        result = xl6ErrorScopeEnd(&scope);
    } else result = (xl6_error_result){false, xrtTakeError()};
    if (!result.ok) {
        xl6CallbackFailureRecordV1(result);
        xl6HttpTunnelAbort(&event);
    }
    /* Close can be synchronous inside a transport operation. Do not free
     * its owner while an outer dispatch still needs the same callback. */
    xnetworker* worker = state->worker;
    if (--state->depth == 0 && state->terminal) dropTunnel(state);
    xl6ForeignNetDeferViewsV1(worker);
}

static void tcpRead(xnetstream* stream, xnetbuf* buffer, ptr data)
{
    (void)stream; (void)buffer;
    dispatch(data, HTTP_TUNNEL_READ, XNET_RESULT_OK, NULL);
}

static void tcpHigh(xnetstream* stream, size_t size, ptr data)
{
    (void)stream; (void)size;
    dispatch(data, HTTP_TUNNEL_HIGH_WATER, XNET_RESULT_OK, NULL);
}

static void tcpLow(xnetstream* stream, size_t size, ptr data)
{
    (void)stream; (void)size;
    dispatch(data, HTTP_TUNNEL_WRITABLE, XNET_RESULT_OK, NULL);
}

static void tlsRead(xtlsstream* stream, const xnetbuf* buffer, ptr data)
{
    (void)stream; (void)buffer;
    dispatch(data, HTTP_TUNNEL_READ, XNET_RESULT_OK, NULL);
}

#define HTTP_TUNNEL_SIGNAL(name, type, kind) \
    static void name(type* stream, ptr data) \
    { (void)stream; dispatch(data, kind, XNET_RESULT_OK, NULL); }

HTTP_TUNNEL_SIGNAL(tcpEnd, xnetstream, HTTP_TUNNEL_END)
HTTP_TUNNEL_SIGNAL(tcpDrain, xnetstream, HTTP_TUNNEL_DRAIN)
HTTP_TUNNEL_SIGNAL(tlsEnd, xtlsstream, HTTP_TUNNEL_END)
HTTP_TUNNEL_SIGNAL(tlsWritable, xtlsstream, HTTP_TUNNEL_WRITABLE)
HTTP_TUNNEL_SIGNAL(tlsDrain, xtlsstream, HTTP_TUNNEL_DRAIN)

static void tcpClose(xnetstream* stream, xnetresult result, const xerror* error, ptr data)
{
    (void)stream;
    dispatch(data, HTTP_TUNNEL_CLOSE, result, error);
}

static void tlsClose(xtlsstream* stream, xnetresult result, const xerror* error, ptr data)
{
    (void)stream;
    dispatch(data, HTTP_TUNNEL_CLOSE, result, error);
}

static void handoff(xhttpconn* connection, xnetresult result, xhttpupgrade upgrade,
    const xerror* error, ptr data)
{
    static const xnetstreamevents tcp = {
        .Read = tcpRead, .End = tcpEnd, .HighWater = tcpHigh, .LowWater = tcpLow,
        .Drain = tcpDrain, .Close = tcpClose
    };
    static const xtlsstreamevents tls = {
        .Read = tlsRead, .End = tlsEnd, .Writable = tlsWritable, .Drain = tlsDrain, .Close = tlsClose
    };
    XL6HttpTunnel* state = data;
    (void)connection;
    if (result != XNET_RESULT_OK) {
        dispatch(state, HTTP_TUNNEL_FAILED, result, error);
        return;
    }
    state->tls = upgrade.Tls != NULL;
    /* HTTP pauses TCP while the response drains. Resume posts a command
     * to this Worker, so the event table is installed before input runs.
     * TLS drives input automatically once buffered plaintext is consumed. */
    bool installed = upgrade.Tls ? xrtTlsStreamSetEvents(upgrade.Tls, &tls, state)
                                : xrtNetStreamResume(upgrade.Tcp) && xrtNetStreamSetEvents(upgrade.Tcp, &tcp, state);
    if (!installed) {
        xerror* failure = xrtTakeError();
        xrtHttpUpgradeAbort(&upgrade);
        dispatch(state, HTTP_TUNNEL_FAILED, XNET_RESULT_ERROR, failure);
        xrtErrorFree(failure);
        return;
    }
    state->transport = upgrade;
    dispatch(state, HTTP_TUNNEL_OPEN, XNET_RESULT_OK, NULL);
}

static XL6HttpTunnel* prepareTunnel(xhttpconn* connection, XL6HttpTunnelHandler handler,
    void* data, const XL6HttpServiceOwner* owner)
{
    XL6HttpTunnel* state = xrtCalloc(1, sizeof(*state));
    if (!state) return NULL;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(state);
        return NULL;
    }
    state->handler = handler;
    state->data = data;
    state->owner = *owner;
    state->worker = xrtHttpConnWorker(connection);
    return state;
}

static int submitted(XL6HttpTunnel* state, int result)
{
    if (result != XNET_RESULT_OK) {
        xerror* primary = xrtTakeError();
        dropTunnel(state);
        xrtSetErrorTake(primary);
    }
    return result;
}

int xl6HttpUpgradeReply(xhttpconn* connection, const xhttpreply* reply,
    XL6HttpTunnelHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    XL6HttpTunnel* state = prepareTunnel(connection, handler, data, owner);
    if (!state) return XNET_RESULT_ERROR;
    return submitted(state, xrtHttpConnUpgrade(connection, reply, handoff, state));
}

int xl6HttpUpgradeBytes(xhttpconn* connection, xbytesview response,
    XL6HttpTunnelHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    XL6HttpTunnel* state = prepareTunnel(connection, handler, data, owner);
    if (!state) return XNET_RESULT_ERROR;
    return submitted(state, xrtHttpConnUpgradeRaw(connection, response, handoff, state));
}

int xl6HttpUpgradeBody(xhttpconn* connection, xhttpbody* body,
    XL6HttpTunnelHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    XL6HttpTunnel* state = prepareTunnel(connection, handler, data, owner);
    if (!state) return XNET_RESULT_ERROR;
    /* The native API consumes a tunnel plan on every path. Create it here
     * from a retained body so no language alias can outlive a moved plan. */
    const xhttpserverrequest* request = xrtHttpConnRequest(connection);
    if (!request || !(xrtHttpServerRequestFlags(request) & XHTTP_SERVER_REQUEST_UPGRADE)) {
        xrtSetErrorKind(XERR_PROTOCOL);
        return submitted(state, XNET_RESULT_ERROR);
    }
    uint64 size = xrtHttpBodyLength(body);
    if (!size || size == XHTTP_BODY_UNKNOWN) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return submitted(state, XNET_RESULT_ERROR);
    }
    xhttp1serverresponse* response = xrtHttpBridgeServerWireBody(body, size, false, true);
    if (!response) return submitted(state, XNET_RESULT_ERROR);
    return submitted(state, xrtHttpConnUpgradeResponse(connection, response, handoff, state));
}
