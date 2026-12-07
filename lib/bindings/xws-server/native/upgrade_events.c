#include "xlang_xws_server.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>

typedef struct UpgradeCallbacks {
    volatile int32 references;
    XL6XwsUpgradeDone done;
    void* doneData;
    XL6HttpServiceOwner doneOwner;
    XL6XwsServerEvents events;
    XL6HttpServiceOwner eventOwner;
    bool eventsPending;
} UpgradeCallbacks;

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
    UpgradeCallbacks* callbacks = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(callbacks->events.MessageBegin, connection, info, callbacks->events.Data);
    eventFailure(connection, outcome);
}

static void messageEnd(xwsconn* connection, void* data)
{
    UpgradeCallbacks* callbacks = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(callbacks->events.MessageEnd, connection, callbacks->events.Data);
    eventFailure(connection, outcome);
}

#define XWS_PAYLOAD_EVENT(name, field) \
static void name(xwsconn* connection, xbytesview bytes, void* data) \
{ \
    UpgradeCallbacks* callbacks = data; \
    xl6_error_result outcome; \
    XWS_EVENT_DISPATCH(callbacks->events.field, connection, &bytes, callbacks->events.Data); \
    eventFailure(connection, outcome); \
}

XWS_PAYLOAD_EVENT(messageData, MessageData)
XWS_PAYLOAD_EVENT(ping, Ping)
XWS_PAYLOAD_EVENT(pong, Pong)
#undef XWS_PAYLOAD_EVENT

#define XWS_PENDING_EVENT(name, field) \
static void name(xwsconn* connection, size_t pending, void* data) \
{ \
    UpgradeCallbacks* callbacks = data; \
    xl6_error_result outcome; \
    XWS_EVENT_DISPATCH(callbacks->events.field, connection, pending, callbacks->events.Data); \
    eventFailure(connection, outcome); \
}

XWS_PENDING_EVENT(backpressure, Backpressure)
XWS_PENDING_EVENT(writable, Writable)
#undef XWS_PENDING_EVENT

static void drain(xwsconn* connection, void* data)
{
    UpgradeCallbacks* callbacks = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(callbacks->events.Drain, connection, callbacks->events.Data);
    eventFailure(connection, outcome);
}

static void connectionError(xwsconn* connection, const xerror* error, void* data)
{
    UpgradeCallbacks* callbacks = data;
    xl6_error_result outcome;
    XWS_EVENT_DISPATCH(callbacks->events.Error, connection, error, callbacks->events.Data);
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
#undef XWS_EVENT_DISPATCH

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
        *events = (xwsconnevents){.MessageBegin = callbacks->MessageBegin ? messageBegin : NULL,
            .MessageData = callbacks->MessageData ? messageData : NULL, .MessageEnd = callbacks->MessageEnd ? messageEnd : NULL,
            .Ping = callbacks->Ping ? ping : NULL, .Pong = callbacks->Pong ? pong : NULL,
            .Backpressure = callbacks->Backpressure ? backpressure : NULL, .Writable = callbacks->Writable ? writable : NULL,
            .Drain = callbacks->Drain ? drain : NULL, .Error = callbacks->Error ? connectionError : NULL, .Close = closeConnection};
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
