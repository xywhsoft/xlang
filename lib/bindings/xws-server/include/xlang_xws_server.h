#ifndef XLANG_XWS_SERVER_H
#define XLANG_XWS_SERVER_H

#include "xlang_xws_server_runtime.h"
#include "xlang_xws_connection.h"
#include "xlang_http_service.h"
#include "xlang_xhttp_server.h"

typedef struct XL6XwsServerConfig {
    XL6XwsConnectionConfig Connection;
    bool EnableDeflate, RequireDeflate;
} XL6XwsServerConfig;

typedef void (*XL6XwsInspectHandshake)(ptr, const xwsserverhandshake*);
typedef void (*XL6XwsInspectHandshakeError)(ptr, const xerror*);
typedef void (*XL6XwsEditHeaders)(ptr, xhttpheaders*);
typedef void (*XL6XwsInspectReply)(ptr, const xhttpreply*);
typedef bool (*XL6XwsSelectDeflate)(ptr, const xwsdeflate*, xwsdeflate*);

typedef struct XL6XwsDeflatePolicy {
    XL6XwsSelectDeflate select;
    ptr data;
} XL6XwsDeflatePolicy;

typedef struct XL6XwsUpgradeCompletion {
    int Result;
    xwsconn* Connection;
    const xerror* Error;
} XL6XwsUpgradeCompletion;

typedef void (*XL6XwsUpgradeDone)(xhttpconn*, const XL6XwsUpgradeCompletion*, void*);

typedef struct XL6XwsServerEvents {
    void (*MessageBegin)(xwsconn*, const xwsmessageinfo*, void*);
    void (*MessageData)(xwsconn*, const xbytesview*, void*);
    void (*MessageEnd)(xwsconn*, void*);
    void (*Ping)(xwsconn*, const xbytesview*, void*);
    void (*Pong)(xwsconn*, const xbytesview*, void*);
    void (*Backpressure)(xwsconn*, size_t, void*);
    void (*Writable)(xwsconn*, size_t, void*);
    void (*Drain)(xwsconn*, void*);
    void (*Error)(xwsconn*, const xerror*, void*);
    void (*Close)(xwsconn*, const xwsconnclose*, void*);
    void* Data;
} XL6XwsServerEvents;

typedef struct XL6XwsServerRouteConfig {
    XL6XwsServerConfig Server;
    int Origin;
} XL6XwsServerRouteConfig;

typedef struct XL6XwsRouteHandlers {
    XL6XwsServerEvents Events;
    bool (*Authorize)(xhttpconn*, const xhttpserverrequest*, const XL6HttpRouteParams*,
        const xwsserverhandshake*, void*);
    void (*Open)(xhttpconn*, xwsconn*, void*);
    void (*Error)(xhttpconn*, const xerror*, void*);
    void (*Release)(void*);
    XL6XwsSelectDeflate SelectDeflate;
} XL6XwsRouteHandlers;

bool xl6XwsServerRoute(xhttpserverrouter*, xstrview, const XL6XwsServerRouteConfig*, xstrview,
    const XL6XwsRouteHandlers*, const XL6HttpServiceOwner*);

int xl6XwsUpgradeWithEvents(xhttpconn*, const XL6XwsServerConfig*, xstrview, XL6XwsUpgradeDone,
    void*, const XL6HttpServiceOwner*, const XL6XwsServerEvents*, const XL6HttpServiceOwner*, XL6XwsSelectDeflate, ptr);
int xl6XwsUpgradeAcceptWithEvents(xhttpconn*, const XL6XwsServerConfig*, xstrview,
    const xwsserverhandshake*, const xhttpheaders*, XL6XwsUpgradeDone,
    void*, const XL6HttpServiceOwner*, const XL6XwsServerEvents*, const XL6HttpServiceOwner*);
bool xl6XwsServerCheck(const xhttpserverrequest*, const XL6XwsServerConfig*, xstrview,
    XL6XwsInspectHandshake, ptr, XL6XwsInspectHandshakeError, ptr, XL6XwsSelectDeflate, ptr);
bool xl6XwsServerWithHeaders(XL6XwsEditHeaders, ptr);
bool xl6XwsServerWithReply(const xwsserverhandshake*, XL6XwsInspectReply, ptr);

bool xl6XwsServerSelectDeflate(const xwsdeflate*, xwsdeflate*, ptr);
extern const XL6_ForeignViewDescriptorV1 xl6XwsUpgradeFuturePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XwsUpgradeResultPolicy;

static inline bool xl6XwsServerCheckRequest(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, XL6XwsInspectHandshake inspect, ptr data, XL6XwsInspectHandshakeError onError, ptr errorData,
    XL6XwsSelectDeflate select, ptr deflateData)
{
    return xl6XwsServerCheck(request, config, protocols, inspect, data, onError, errorData, select, deflateData);
}

static inline int xl6XwsServerReject(xhttpconn* connection, const xerror* error)
{
    return xrtWsServerReject(connection, error);
}

static inline int xl6XwsServerRejectInternal(xhttpconn* connection) { return xrtWsServerReject(connection, NULL); }

static inline int xl6XwsServerReply(const xwsserverhandshake* handshake, xhttpreply** reply)
{
    *reply = xrtWsServerReply(handshake);
    return *reply ? 0 : -1;
}

static inline uint32 xl6XwsServerErrorKind(const xerror* error) { return xrtErrorKind(error); }

static inline xwsserverconfig xl6XwsServerNativeConfig(const XL6XwsServerConfig* config, xstrview protocols)
{
    return (xwsserverconfig){.Connection = xl6XwsNativeConfig(&config->Connection, (xstrview){0}),
        .Protocols = protocols, .EnableDeflate = config->EnableDeflate, .RequireDeflate = config->RequireDeflate};
}

static inline void xl6XwsServerSetDeflatePolicy(xwsserverconfig* config, XL6XwsDeflatePolicy* policy)
{
    if (!policy->select) return;
    config->AcceptDeflate = xl6XwsServerSelectDeflate;
    config->DeflateData = policy;
}

static inline int xl6XwsUpgradeAsync(xhttpconn* connection, const XL6XwsServerConfig* config,
    xstrview protocols, XL6XwsSelectDeflate select, ptr data, xfuture** output)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    XL6XwsDeflatePolicy policy = {select, data};
    xl6XwsServerSetDeflatePolicy(&native, &policy);
    *output = xrtWsUpgradeAsync(connection, &native, NULL, NULL);
    if (!*output) return -1;
    // Successful optional-header lookups can leave the same diagnostic as xrtWsUpgrade.
    xrtErrorFree(xrtTakeError());
    return 0;
}

static inline void xl6XwsDropUpgradeFuture(xfuture* future)
{
    if (!future) return;
    xerror* primary = xrtTakeError();
    (void)xrtFutureCancel(future);
    xrtFutureDestroy(future);
    xrtSetErrorTake(primary);
}

static inline int xl6XwsUpgradeResultRetain(xwsserverresult* result, xwsserverresult** output)
{
    *output = xrtWsServerResultRef(result);
    return *output ? 0 : -1;
}

static inline int xl6XwsUpgradeFutureResult(const xfuture* future, xwsserverresult** output)
{
    xfutureresult result;
    *output = NULL;
    if (!xrtFutureResult(future, &result)) {
        if (xrtErrorKind(xrtGetError()) != XERR_AGAIN) return -1;
        xrtClearError();
        return 0;
    }
    if (result.State != XFUTURE_RESOLVED) return 0;
    return xl6XwsUpgradeResultRetain(result.Value, output);
}

typedef void (*XL6XwsInspectConnection)(ptr, const xwsconn*);
typedef struct XL6XwsUpgradeInfo {
    bool HasConnection;
    uint32 State, Role;
} XL6XwsUpgradeInfo;

int xl6XwsUpgradeRead(const xwsserverresult* result, XL6XwsUpgradeInfo* output);
bool xl6XwsUpgradeHasConnection(const xwsserverresult* result);
bool xl6XwsUpgradeWithConnection(const xwsserverresult* result, XL6XwsInspectConnection inspect, ptr data);
int xl6XwsUpgradeTakeConnection(xwsserverresult* result, xwsconn** output);

static inline void xl6XwsServerDeflateParameters(const xwsdeflate* value, xwsdeflate* output) { *output = *value; }
static inline void xl6XwsServerDeflateReplace(xwsdeflate* output, const xwsdeflate* value) { *output = *value; }

static inline void xl6XwsServerConfigInit(XL6XwsServerConfig* output)
{
    xwsserverconfig config;
    xrtWsServerConfigInit(&config);
    *output = (XL6XwsServerConfig){xl6XwsConnectionOptions(&config.Connection), config.EnableDeflate, config.RequireDeflate};
}

static inline void xl6XwsServerRouteConfigInit(XL6XwsServerRouteConfig* output)
{
    xwsserverrouteconfig route;
    xrtWsServerRouteConfigInit(&route);
    *output = (XL6XwsServerRouteConfig){{xl6XwsConnectionOptions(&route.Server.Connection),
        route.Server.EnableDeflate, route.Server.RequireDeflate}, (int)route.Origin};
}

static inline bool xl6XwsServerConfigValid(const XL6XwsServerConfig* config, xstrview protocols)
{
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    return xrtWsServerConfigValid(&native);
}

static inline xstrview xl6XwsServerHandshakeAccept(const xwsserverhandshake* value)
{
    return (xstrview){value->Accept, XWS_ACCEPT_SIZE};
}

static inline xstrview xl6XwsServerHandshakeProtocol(const xwsserverhandshake* value) { return value->Protocol; }
/* An empty offer cannot identify a negotiated subprotocol. */
static inline bool xl6XwsServerHandshakeMatchesProtocol(const xwsserverhandshake* value, xstrview expected)
{
    return expected.Size && xrtStrEqual(value->Protocol, expected);
}

static inline bool xl6XwsUpgradeMatchesProtocol(const xwsconn* connection, xstrview expected)
{
    return expected.Size && xrtStrEqual(xrtWsConnProtocol(connection), expected);
}

static inline xstrview xl6XwsServerHandshakeExtensions(const xwsserverhandshake* value)
{
    return value->DeflateEnabled ? (xstrview){value->Extensions, strlen(value->Extensions)} : (xstrview){0};
}

static inline void xl6XwsServerHandshakeDeflate(const xwsserverhandshake* value, xwsdeflate* output)
{
    *output = value->Deflate;
}

#endif
