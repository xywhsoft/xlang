#ifndef XLANG_HTTP_MUX_H
#define XLANG_HTTP_MUX_H
#include "xlang_http_service.h"

/* The C verb shortcuts borrow their user pointer. Language closures use
 * the corresponding RouteEvents registration with a real release hook. */
static inline bool xl6HttpServerGet(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("GET"), pattern, handler, data, owner);
}

static inline bool xl6HttpServerPost(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("POST"), pattern, handler, data, owner);
}

static inline bool xl6HttpServerPut(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("PUT"), pattern, handler, data, owner);
}

static inline bool xl6HttpServerPatch(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("PATCH"), pattern, handler, data, owner);
}

static inline bool xl6HttpServerDelete(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("DELETE"), pattern, handler, data, owner);
}

static inline bool xl6HttpServerAny(xhttpserverrouter* router, xstrview pattern,
    XL6HttpRouteHandler handler, void* data, const XL6HttpServiceOwner* owner)
{
    return xl6HttpServerRoute(router, XRT_STR_LITERAL("*"), pattern, handler, data, owner);
}

static inline int xl6HttpServerDispatch(const xhttpserverrouter* router, xhttpconn* connection)
{
    const xhttpserverrequest* request = xrtHttpConnRequest(connection);
    if (!request) {
        xrtSetErrorKind(XERR_STATE);
        return XHTTP_ROUTER_ERROR;
    }
    return xrtHttpServerRouterDispatch(router, xrtHttpConnServer(connection), connection, request);
}

static inline int xl6HttpRespond(xhttpconn* connection, const xhttpreply* reply)
{
    return xrtHttpConnRespond(connection, reply);
}

typedef struct XL6HttpMiddlewareHandlers {
    bool (*Handle)(xhttpserver*, xhttpconn*, const xhttpserverrequest*, const XL6HttpRouteParams*,
        xhttpservernext*, void*);
    void (*Release)(void*);
    void* Data;
} XL6HttpMiddlewareHandlers;

bool xl6HttpServerUse(xhttpserverrouter*, const XL6HttpMiddlewareHandlers*, const XL6HttpServiceOwner*);
extern const XL6_ForeignViewDescriptorV1 xl6HttpServerMuxPolicy;
typedef void (*XL6HttpMuxVisitor)(xhttpserverrouter*, void*);

static inline int xl6HttpServerMuxOpen(const xhttpservermuxconfig* config, xhttpservermux** output)
{
    *output = xrtHttpServerMuxCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6HttpServerMuxRetain(xhttpservermux* mux, xhttpservermux** output)
{
    *output = xrtHttpServerMuxRef(mux);
    return *output ? 0 : -1;
}

static inline int xl6HttpServerMuxStats(xhttpservermux* mux, xhttpservermuxstats* output)
{
    return xrtHttpServerMuxStats(mux, output) ? 0 : -1;
}

static inline int xl6HttpServerMuxRemove(xhttpservermux* mux, xstrview host, int* status)
{
    *status = xrtHttpServerMuxRemove(mux, host);
    return *status == XHTTP_SERVER_MUX_ERROR ? -1 : 0;
}

int xl6HttpServerMuxMatch(xhttpservermux*, xstrview, XL6HttpMuxVisitor, void*, int*);
int xl6HttpServerMuxStart(xhttpservermux*, xvalue*, xvalue*, const XL6HttpServiceConfig*, xhttpserver**);
int xl6HttpServerMuxStartTls(xhttpservermux*, xvalue*, xvalue*, const XL6HttpServiceConfig*,
    xvalue*, xvalue*, xhttpserver**);
#define xl6HttpServerMuxStartTlsWithOptions xl6HttpServerMuxStartTls
int xl6HttpServerMuxStartMany(xhttpservermux*, xvalue*, xvalue*, const XL6HttpServiceConfig*, xhttpserver**);
int xl6HttpServerMuxStartManyTls(xhttpservermux*, xvalue*, xvalue*, const XL6HttpServiceConfig*,
    xvalue*, xvalue*, xhttpserver**);
#define xl6HttpServerMuxStartManyTlsWithOptions xl6HttpServerMuxStartManyTls

#endif
