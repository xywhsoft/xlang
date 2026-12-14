#include "xlang_xws_server.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>

/* Both event owners start with the table used by the shared connection
 * handlers. Upgrade retires it at Close, a fixed route at final Release. */
typedef struct UpgradeCallbacks {
    XL6XwsServerEvents events;
    volatile int32 references;
    XL6XwsUpgradeDone done;
    void* doneData;
    XL6HttpServiceOwner doneOwner;
    XL6HttpServiceOwner eventOwner;
    bool eventsPending;
} UpgradeCallbacks;

typedef struct RouteCallbacks {
    XL6XwsRouteHandlers handlers;
    XL6HttpServiceOwner owner;
    XL6XwsDeflatePolicy policy;
} RouteCallbacks;

_Static_assert(offsetof(UpgradeCallbacks, events) == 0 && offsetof(RouteCallbacks, handlers) == 0 &&
    offsetof(XL6XwsRouteHandlers, Events) == 0, "shared connection event userdata");

static void releaseCallbacks(UpgradeCallbacks* callbacks)
{
    if (xrtRefRelease(&callbacks->references) == 0) xrtFree(callbacks);
}

static void dropEvents(UpgradeCallbacks* callbacks)
{
    if (!callbacks->eventsPending) return;
    callbacks->eventsPending = false;
    (void)callbacks->eventOwner.Drop(callbacks->eventOwner.reference.Data);
    releaseCallbacks(callbacks);
}

#define XWS_EVENT_DISPATCH(callback, ...) do { \
    xl6_error_scope eventScope = {0}; \
    if (xl6ErrorScopeBegin(&eventScope)) { \
        callback(__VA_ARGS__); \
        outcome = xl6ErrorScopeEnd(&eventScope); \
    } else { \
        outcome = (xl6_error_result){false, xrtTakeError()}; \
    } \
} while (0)

static void eventFailure(xwsconn* connection, xl6_error_result outcome)
{
    if (outcome.ok) return;
    (void)xrtWsConnAbort(connection);
    xl6CallbackFailureRecordV1(outcome);
}

static void messageBegin(xwsconn* connection, const xwsmessageinfo* info, void* data)
{
    const XL6XwsServerEvents* events = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(events->MessageBegin, connection, info, events->Data);
    eventFailure(connection, outcome);
}

static void messageEnd(xwsconn* connection, void* data)
{
    const XL6XwsServerEvents* events = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(events->MessageEnd, connection, events->Data);
    eventFailure(connection, outcome);
}

#define XWS_PAYLOAD_EVENT(name, field) \
static void name(xwsconn* connection, xbytesview bytes, void* data) \
{ \
    const XL6XwsServerEvents* events = data; \
    xl6_error_result outcome; \
    XWS_EVENT_DISPATCH(events->field, connection, &bytes, events->Data); \
    eventFailure(connection, outcome); \
}

XWS_PAYLOAD_EVENT(messageData, MessageData)
XWS_PAYLOAD_EVENT(ping, Ping)
XWS_PAYLOAD_EVENT(pong, Pong)
#undef XWS_PAYLOAD_EVENT

#define XWS_PENDING_EVENT(name, field) \
static void name(xwsconn* connection, size_t pending, void* data) \
{ \
    const XL6XwsServerEvents* events = data; \
    xl6_error_result outcome; \
    XWS_EVENT_DISPATCH(events->field, connection, pending, events->Data); \
    eventFailure(connection, outcome); \
}

XWS_PENDING_EVENT(backpressure, Backpressure)
XWS_PENDING_EVENT(writable, Writable)
#undef XWS_PENDING_EVENT

static void drain(xwsconn* connection, void* data)
{
    const XL6XwsServerEvents* events = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(events->Drain, connection, events->Data);
    eventFailure(connection, outcome);
}

static void connectionError(xwsconn* connection, const xerror* error, void* data)
{
    const XL6XwsServerEvents* events = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(events->Error, connection, error, events->Data);
    eventFailure(connection, outcome);
}

static void closeConnection(xwsconn* connection, const xwsconnclose* close, void* data)
{
    UpgradeCallbacks* callbacks = data;
    xl6_error_result outcome = {true, NULL};
    if (callbacks->events.Close) {
        XWS_EVENT_DISPATCH(callbacks->events.Close, connection, close, callbacks->events.Data);
    }
    dropEvents(callbacks);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
}

static void completeUpgrade(xhttpconn* http, xnetresult result, xwsconn* connection, const xerror* error, void* data)
{
    UpgradeCallbacks* callbacks = data;
    const XL6XwsUpgradeCompletion value = {result, connection, error};
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(callbacks->done, http, &value, callbacks->doneData);
    if (connection) {
        if (outcome.ok) xrtWsConnDestroy(connection);
        else xl6XwsDropUnpublished(connection);
    }
    (void)callbacks->doneOwner.Drop(callbacks->doneOwner.reference.Data);
    if (!connection) dropEvents(callbacks);
    releaseCallbacks(callbacks);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
}

static bool authorizeRoute(xhttpconn* http, const xhttpserverrequest* request, const xhttprouteparam* params,
    size_t count, const xwsserverhandshake* handshake, ptr data)
{
    const XL6XwsRouteHandlers* handlers = data;
    const XL6HttpRouteParams captures = {params, count};
    bool allowed = false;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(allowed = handlers->Authorize, http, request, &captures, handshake, handlers->Events.Data);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
    return outcome.ok && allowed;
}

static void openRoute(xhttpconn* http, xwsconn* connection, ptr data)
{
    const XL6XwsRouteHandlers* handlers = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(handlers->Open, http, connection, handlers->Events.Data);
    eventFailure(connection, outcome);
}

static void routeError(xhttpconn* http, const xerror* error, ptr data)
{
    const XL6XwsRouteHandlers* handlers = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(handlers->Error, http, error, handlers->Events.Data);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
}

static void closeRouteConnection(xwsconn* connection, const xwsconnclose* close, ptr data)
{
    const XL6XwsServerEvents* events = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(events->Close, connection, close, events->Data);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
}

static void dropRoute(RouteCallbacks* state)
{
    (void)state->owner.Drop(state->owner.reference.Data);
    xrtFree(state);
}

static void releaseRoute(ptr data)
{
    RouteCallbacks* state = data;
    xl6_error_result outcome = {true, NULL};
    if (state->handlers.Release) {
        XWS_EVENT_DISPATCH(state->handlers.Release, state->handlers.Events.Data);
    }
    dropRoute(state);
    if (!outcome.ok) xl6CallbackFailureRecordV1(outcome);
}
#undef XWS_EVENT_DISPATCH

static xwsconnevents connectionEvents(const XL6XwsServerEvents* callbacks)
{
    return (xwsconnevents){.MessageBegin = callbacks->MessageBegin ? messageBegin : NULL,
        .MessageData = callbacks->MessageData ? messageData : NULL, .MessageEnd = callbacks->MessageEnd ? messageEnd : NULL,
        .Ping = callbacks->Ping ? ping : NULL, .Pong = callbacks->Pong ? pong : NULL,
        .Backpressure = callbacks->Backpressure ? backpressure : NULL, .Writable = callbacks->Writable ? writable : NULL,
        .Drain = callbacks->Drain ? drain : NULL, .Error = callbacks->Error ? connectionError : NULL};
}

bool xl6XwsServerRoute(xhttpserverrouter* router, xstrview pattern, const XL6XwsServerRouteConfig* config,
    xstrview protocols, const XL6XwsRouteHandlers* handlers, const XL6HttpServiceOwner* owner)
{
    xwsserverrouteconfig route = {.Server = xl6XwsServerNativeConfig(&config->Server, protocols),
        .Origin = (xwsserveroriginpolicy)config->Origin};
    if (!owner || !owner->reference.Data) return xrtWsServerRoute(router, pattern, &route);

    RouteCallbacks* state = xrtMalloc(sizeof(*state));
    if (!state) return false;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(state);
        return false;
    }
    state->handlers = *handlers;
    state->owner = *owner;
    state->policy = (XL6XwsDeflatePolicy){handlers->SelectDeflate, handlers->Events.Data};
    xl6XwsServerSetDeflatePolicy(&route.Server, &state->policy);
    route.Authorize = handlers->Authorize ? authorizeRoute : NULL;
    route.Open = handlers->Open ? openRoute : NULL;
    route.Error = handlers->Error ? routeError : NULL;
    route.Events = connectionEvents(&handlers->Events);
    route.Events.Close = handlers->Events.Close ? closeRouteConnection : NULL;
    route.Release = releaseRoute;
    route.Data = state;
    if (xrtWsServerRoute(router, pattern, &route)) return true;
    /* XRT only takes ownership on success. Rollback must not notify Release. */
    xerror* primary = xrtTakeError();
    dropRoute(state);
    xrtSetErrorTake(primary);
    return false;
}

static UpgradeCallbacks* prepareCallbacks(xwsconnevents* events,
    XL6XwsUpgradeDone done, void* doneData, const XL6HttpServiceOwner* doneOwner,
    const XL6XwsServerEvents* callbacks, const XL6HttpServiceOwner* eventOwner)
{
    UpgradeCallbacks* state = xrtCalloc(1, sizeof(*state));
    if (!state) return NULL;
    if (!doneOwner->Hold(doneOwner->reference.Data)) {
        xrtFree(state);
        return NULL;
    }
    state->references = 1;
    state->done = done;
    state->doneData = doneData;
    state->doneOwner = *doneOwner;
    if (eventOwner && eventOwner->reference.Data) {
        if (!eventOwner->Hold(eventOwner->reference.Data)) {
            xerror* primary = xrtTakeError();
            (void)doneOwner->Drop(doneOwner->reference.Data);
            releaseCallbacks(state);
            xrtSetErrorTake(primary);
            return NULL;
        }
        state->references = 2;
        state->eventsPending = true;
        state->events = *callbacks;
        state->eventOwner = *eventOwner;
        *events = connectionEvents(callbacks);
        events->Close = closeConnection;
    }
    return state;
}

static int finishSubmission(UpgradeCallbacks* state, int result)
{
    if (result == XNET_RESULT_OK) {
        // The upstream null optional-header lookup may leave a diagnostic after accepting the request.
        xrtErrorFree(xrtTakeError());
        return result;
    }
    xerror* primary = xrtTakeError();
    dropEvents(state);
    (void)state->doneOwner.Drop(state->doneOwner.reference.Data);
    releaseCallbacks(state);
    xrtSetErrorTake(primary);
    return result;
}

int xl6XwsUpgradeWithEvents(xhttpconn* connection, const XL6XwsServerConfig* config, xstrview protocols,
    XL6XwsUpgradeDone done, void* doneData, const XL6HttpServiceOwner* doneOwner,
    const XL6XwsServerEvents* callbacks, const XL6HttpServiceOwner* eventOwner, XL6XwsSelectDeflate select, ptr deflateData)
{
    xwsconnevents events;
    UpgradeCallbacks* state = prepareCallbacks(&events, done, doneData, doneOwner, callbacks, eventOwner);
    if (!state) return XNET_RESULT_ERROR;
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    XL6XwsDeflatePolicy policy = {select, deflateData};
    xl6XwsServerSetDeflatePolicy(&native, &policy);
    int result = xrtWsUpgrade(connection, &native, state->eventsPending ? &events : NULL, state, completeUpgrade, state);
    return finishSubmission(state, result);
}

int xl6XwsUpgradeAcceptWithEvents(xhttpconn* connection, const XL6XwsServerConfig* config, xstrview protocols,
    const xwsserverhandshake* handshake, const xhttpheaders* headers, XL6XwsUpgradeDone done,
    void* doneData, const XL6HttpServiceOwner* doneOwner, const XL6XwsServerEvents* callbacks,
    const XL6HttpServiceOwner* eventOwner)
{
    xwsconnevents events;
    UpgradeCallbacks* state = prepareCallbacks(&events, done, doneData, doneOwner, callbacks, eventOwner);
    if (!state) return XNET_RESULT_ERROR;
    const xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    int result = xrtWsUpgradeAccept(connection, &native, handshake, headers, state->eventsPending ? &events : NULL,
        state, completeUpgrade, state);
    return finishSubmission(state, result);
}
