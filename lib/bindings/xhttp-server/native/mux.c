#include "xlang_http_mux.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl6_foreign_resource.h>
#include <__xl_runtime/xl_foreign_error.h>

static bool destroyMux(void* raw)
{
    xrtHttpServerMuxDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6HttpServerMuxPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-server.mux", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyMux
};

int xl6HttpServerMuxMatch(xhttpservermux* mux, xstrview host, XL6HttpMuxVisitor visit, void* data, int* status)
{
    xhttpserverrouter* router = NULL;
    *status = xrtHttpServerMuxMatch(mux, host, &router);
    if (*status == XHTTP_SERVER_MUX_ERROR) return -1;
    if (!router) return 0;

    /* Match has released the mux lock and returned one independent owner.
     * A visitor may replace the host or keep its own reference. */
    if (visit) visit(router, data);
    xerror* primary = xrtTakeError();
    xrtHttpServerRouterDestroy(router);
    if (primary) xrtSetErrorTake(primary);
    return 0;
}

typedef struct Middleware {
    XL6HttpMiddlewareHandlers Handlers;
    XL6HttpServiceOwner Owner;
} Middleware;

static bool dispatchMiddleware(xhttpserver* server, xhttpconn* connection,
    const xhttpserverrequest* request, const xhttprouteparam* params, size_t count,
    xhttpservernext* next, void* data)
{
    const Middleware* entry = data;
    const XL6HttpRouteParams captures = {params, count};
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    bool ok = entry->Handlers.Handle(server, connection, request, &captures, next, entry->Handlers.Data);
    xl6_error_result result = xl6ErrorScopeEnd(&scope);
    xl6ForeignNetDeferViewsV1(xrtHttpConnWorker(connection));
    if (!result.ok) {
        xrtSetErrorTake(result.error);
        return false;
    }
    return ok;
}

static void dropMiddleware(Middleware* entry)
{
    xerror* primary = xrtTakeError();
    (void)entry->Owner.Drop(entry->Owner.reference.Data);
    xrtFree(entry);
    if (primary) xrtSetErrorTake(primary);
}

static void releaseMiddleware(void* data)
{
    Middleware* entry = data;
    if (entry->Handlers.Release) {
        xl6_error_scope scope = {0};
        xl6_error_result result;
        if (xl6ErrorScopeBegin(&scope)) {
            entry->Handlers.Release(entry->Handlers.Data);
            result = xl6ErrorScopeEnd(&scope);
        } else {
            result = (xl6_error_result){false, xrtTakeError()};
        }
        if (!result.ok) xl6CallbackFailureRecordV1(result);
    }
    dropMiddleware(entry);
}

bool xl6HttpServerUse(xhttpserverrouter* router, const XL6HttpMiddlewareHandlers* handlers,
    const XL6HttpServiceOwner* owner)
{
    Middleware* entry = xrtMalloc(sizeof(*entry));
    if (!entry) return false;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(entry);
        return false;
    }
    *entry = (Middleware){*handlers, *owner};
    if (xrtHttpServerUseOwned(router, dispatchMiddleware, entry, releaseMiddleware)) return true;
    /* An unsuccessful registration must not invoke the user's release. */
    dropMiddleware(entry);
    return false;
}
