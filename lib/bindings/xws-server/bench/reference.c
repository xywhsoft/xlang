#include "reference.h"
#include <string.h>

void xwsServerBenchHeap(UpgradeBenchHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (UpgradeBenchHeap){heap.AllocCount, heap.ReallocCount};
}

static bool allowRoom(xhttpconn* http, const xhttpserverrequest* request, const xhttprouteparam* params,
    size_t count, const xwsserverhandshake* handshake, ptr data)
{
    (void)http;
    (void)request;
    (void)handshake;
    (void)data;
    const xhttprouteparam* room = xrtHttpRouteParam(params, count, XRT_STR_LITERAL("room"));
    return room && room->Value.Size == 6 && memcmp(room->Value.Data, "public", 6) == 0;
}

static void greetRoom(xhttpconn* http, xwsconn* connection, ptr data)
{
    (void)http;
    (void)data;
    if (xrtWsConnText(connection, XRT_STR_LITERAL("ready")) != XNET_RESULT_OK)
        (void)xrtWsConnAbort(connection);
}

bool xwsServerBenchRoute(xhttpserverrouter* router, bool callbacks)
{
    xwsserverrouteconfig config;
    xrtWsServerRouteConfigInit(&config);
    config.Origin = XWS_SERVER_ORIGIN_SAME_HOST;
    config.Server.Protocols = XRT_STR_LITERAL("chat");
    if (callbacks) {
        config.Authorize = allowRoom;
        config.Open = greetRoom;
    }
    return xrtWsServerRoute(router, XRT_STR_LITERAL("/rooms/{room}"), &config);
}

// The benchmark sends one request at a time. Its semaphore publishes the
// Worker write to the measuring thread before either side handles another request.
static xfuture* submittedFuture;

bool xwsServerBenchSubmitFuture(xhttpconn* connection, const XL6XwsServerConfig* config, xstrview protocols)
{
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    submittedFuture = xrtWsUpgradeAsync(connection, &native, NULL, NULL);
    if (!submittedFuture) return false;
    xrtErrorFree(xrtTakeError());
    return true;
}

bool xwsServerBenchTakeFuture(void)
{
    xfuture* pending = submittedFuture;
    submittedFuture = NULL;
    xfutureresult value;
    xwsserverresult* result = NULL;
    if (xrtFutureWaitFor(pending, 5000) == XWAIT_OK && xrtFutureResult(pending, &value) &&
        value.State == XFUTURE_RESOLVED) {
        result = xrtWsServerResultRef(value.Value);
    }
    xrtFutureDestroy(pending);
    if (!result) return false;
    xwsconn* connection = xrtWsServerResultTakeConnection(result);
    xrtWsServerResultDestroy(result);
    if (!connection) return false;
    bool ok = xrtWsConnState(connection) == XWS_CONN_OPEN && xrtWsConnAbort(connection);
    xrtWsConnDestroy(connection);
    return ok;
}

static void complete(xhttpconn* source, xnetresult result, xwsconn* connection, const xerror* error, ptr data)
{
    (void)source;
    (void)data;
    if (!connection) return;
    if (result != XNET_RESULT_OK || error || xrtWsConnText(connection, XRT_STR_LITERAL("ready")) != XNET_RESULT_OK) {
        (void)xrtWsConnAbort(connection);
    }
    xrtWsConnDestroy(connection);
}

int xwsServerBenchUpgrade(xhttpconn* connection, const XL6XwsServerConfig* config, xstrview protocols)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    xnetresult result = xrtWsUpgrade(connection, &native, NULL, NULL, complete, NULL);
    if (result == XNET_RESULT_OK) xrtErrorFree(xrtTakeError());
    return result;
}

int xwsServerBenchUpgradeAccept(xhttpconn* connection, const xhttpserverrequest* request,
    const XL6XwsServerConfig* config, xstrview protocols)
{
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    xwsserverhandshake handshake;
    if (!xrtWsServerCheck(request, &native, &handshake)) return XNET_RESULT_ERROR;
    xhttpheaders* headers = xrtHttpHeadersCreate(NULL);
    if (!headers) return XNET_RESULT_ERROR;
    int result = XNET_RESULT_ERROR;
    if (xrtHttpHeadersAdd(headers, XRT_STR_LITERAL("x-bench"), XRT_STR_LITERAL("checked"))) {
        result = xrtWsUpgradeAccept(connection, &native, &handshake, headers, NULL, NULL, complete, NULL);
    }
    xrtHttpHeadersDestroy(headers);
    if (result == XNET_RESULT_OK) xrtErrorFree(xrtTakeError());
    return result;
}

bool xwsServerBenchReply(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, int count)
{
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    xwsserverhandshake handshake;
    if (!xrtWsServerCheck(request, &native, &handshake)) return false;
    for (int i = 0; i < count; ++i) {
        xhttpreply* reply = xrtWsServerReply(&handshake);
        if (!reply) return false;
        bool switching = xrtHttpReplyStatus(reply) == 101;
        xrtHttpReplyDestroy(reply);
        if (!switching) return false;
    }
    return true;
}

static bool limitWindow(const xwsdeflate* offer, xwsdeflate* response, ptr data)
{
    (void)data;
    if (!(offer->Flags & XWS_DEFLATE_SERVER_MAX_WINDOW)) return false;
    if (response->ServerMaxWindowBits > 12) response->ServerMaxWindowBits = 12;
    return true;
}

bool xwsServerBenchNegotiate(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, int count, bool withPolicy)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    native.AcceptDeflate = withPolicy ? limitWindow : NULL;
    uint8 window = withPolicy ? 12 : 13;
    for (int i = 0; i < count; ++i) {
        xwsserverhandshake handshake;
        if (!xrtWsServerCheck(request, &native, &handshake) ||
            !handshake.DeflateEnabled || handshake.Deflate.ServerMaxWindowBits != window) return false;
    }
    return true;
}


/* This loop owns a single result and never races a transfer. */
bool xwsServerBenchProtocol(const xwsserverresult* result, int count)
{
    for (int i = 0; i < count; ++i) {
        const xwsconn* connection = xrtWsServerResultConnection(result);
        if (!connection || !xrtStrEqual(xrtWsConnProtocol(connection), XRT_STR_LITERAL("demo.v1"))) return false;
    }
    return true;
}

bool xwsServerBenchRead(const xwsserverresult* result, int count, bool details)
{
    for (int i = 0; i < count; ++i) {
        const xwsconn* connection = xrtWsServerResultConnection(result);
        if (!connection) return false;
        if (details && (xrtWsConnState(connection) != XWS_CONN_OPEN ||
                        xrtWsConnRole(connection) != XWS_ROLE_SERVER)) return false;
    }
    return true;
}
