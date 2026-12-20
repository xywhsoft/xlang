#include "xlang_xws_client_future.h"
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>

struct XL6XwsConnectAttempt {
    volatile int32 References;
    xhttpcall* Call;
    xnetengine* Engine;
    xevent Finished;
    xatomic32 Ready;
    xatomicptr Connection;
    xatomicptr Response;
    xnetresult Result;
    xerror* Error;
};

typedef struct ClientCallbacks {
    volatile int32 References;
    XL6XwsConnectAttempt* Attempt;
    XL6XwsClientDone Done;
    void* DoneData;
    XL6XhttpCallbackOwner DoneOwner;
    XL6XwsClientHandlers Events;
    XL6XhttpCallbackOwner EventOwner;
    xerror* CallbackError;
    bool CallbackFailed;
    bool HasEvents;
} ClientCallbacks;

static void releaseAttempt(XL6XwsConnectAttempt* attempt)
{
    if (xrtRefRelease(&attempt->References) != 0) return;
    xerror* primary = xrtTakeError();
    xl6XwsDropUnpublished(xrtAtomicPtrLoad(&attempt->Connection, XMEMORY_ACQUIRE));
    xrtHttpResponseDestroy(xrtAtomicPtrLoad(&attempt->Response, XMEMORY_ACQUIRE));
    xrtErrorFree(attempt->Error);
    xrtHttpCallDestroy(attempt->Call);
    (void)xrtEventUnit(&attempt->Finished);
    xrtFree(attempt);
    xrtSetErrorTake(primary);
}

static XL6XwsConnectAttempt* prepareAttempt(xnetengine* engine)
{
    XL6XwsConnectAttempt* attempt = xrtCalloc(1, sizeof(*attempt));
    if (!attempt) return NULL;
    if (!xrtEventInit(&attempt->Finished, true, false)) {
        xrtFree(attempt);
        return NULL;
    }
    attempt->References = 1;
    attempt->Engine = engine;
    xrtAtomic32Init(&attempt->Ready, 0);
    xrtAtomicPtrInit(&attempt->Connection, NULL);
    xrtAtomicPtrInit(&attempt->Response, NULL);
    return attempt;
}

static void releaseCallbacks(ClientCallbacks* callbacks)
{
    if (xrtRefRelease(&callbacks->References) != 0) return;
    xrtErrorFree(callbacks->CallbackError);
    xrtFree(callbacks);
}

static void finishEvent(ClientCallbacks* callbacks, xwsconn* connection, xl6_error_result result)
{
    if (result.ok) return;
    if (!callbacks->CallbackFailed) callbacks->CallbackError = result.error;
    else xrtErrorFree(result.error);
    callbacks->CallbackFailed = true;
    (void)xrtWsConnAbort(connection);
}

static void messageBegin(xwsconn* connection, const xwsmessageinfo* info, void* data)
{
    ClientCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) {
        finishEvent(callbacks, connection, (xl6_error_result){false, xrtTakeError()});
        return;
    }
    callbacks->Events.MessageBegin(connection, info, callbacks->Events.Data);
    finishEvent(callbacks, connection, xl6ErrorScopeEnd(&scope));
}

static void messageData(xwsconn* connection, xbytesview bytes, void* data)
{
    ClientCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) {
        finishEvent(callbacks, connection, (xl6_error_result){false, xrtTakeError()});
        return;
    }
    callbacks->Events.MessageData(connection, &bytes, callbacks->Events.Data);
    finishEvent(callbacks, connection, xl6ErrorScopeEnd(&scope));
}

static void messageEnd(xwsconn* connection, void* data)
{
    ClientCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) {
        finishEvent(callbacks, connection, (xl6_error_result){false, xrtTakeError()});
        return;
    }
    callbacks->Events.MessageEnd(connection, callbacks->Events.Data);
    finishEvent(callbacks, connection, xl6ErrorScopeEnd(&scope));
}

static void dropEvents(ClientCallbacks* callbacks)
{
    (void)callbacks->EventOwner.Drop(callbacks->EventOwner.reference.Data);
    releaseCallbacks(callbacks);
}

static void closeConnection(xwsconn* connection, const xwsconnclose* close, void* data)
{
    ClientCallbacks* callbacks = data;
    xl6_error_result result = {true, NULL};
    xl6_error_scope scope = {0};
    if (callbacks->Events.Close) {
        if (xl6ErrorScopeBegin(&scope)) {
            const xerror* cause = callbacks->CallbackFailed ? callbacks->CallbackError : xrtWsConnError(connection);
            callbacks->Events.Close(connection, close, cause, callbacks->Events.Data);
            result = xl6ErrorScopeEnd(&scope);
        } else {
            result = (xl6_error_result){false, xrtTakeError()};
        }
    } else if (callbacks->CallbackFailed) {
        result = (xl6_error_result){false, callbacks->CallbackError};
        callbacks->CallbackError = NULL;
    }
    dropEvents(callbacks);
    if (!result.ok) xl6CallbackFailureRecordV1(result);
}

/* Attach and ordinary Connect share message dispatch, callback error
 * handling and the final Close handoff. Each installed stream owns one
 * reference until Close, including when it closes before attach returns. */
static bool wantsEvents(const XL6XwsClientHandlers* handlers)
{
    return handlers->MessageBegin || handlers->MessageData || handlers->MessageEnd || handlers->Close;
}

static bool prepareEvents(ClientCallbacks* callbacks, const XL6XwsClientHandlers* handlers,
    const XL6XhttpCallbackOwner* owner, xwsconnevents* events)
{
    if (!owner->Hold(owner->reference.Data)) return false;
    callbacks->HasEvents = true;
    callbacks->Events = *handlers;
    callbacks->EventOwner = *owner;
    *events = (xwsconnevents){.MessageBegin = handlers->MessageBegin ? messageBegin : NULL,
        .MessageData = handlers->MessageData ? messageData : NULL,
        .MessageEnd = handlers->MessageEnd ? messageEnd : NULL, .Close = closeConnection};
    return true;
}

typedef struct Attach {
    xwsconnconfig Config;
    xwsconnevents Events;
    ClientCallbacks* Callbacks;
    xwsconn* Connection;
} Attach;

static bool takeTcp(void* stream, void* data)
{
    Attach* start = data;
    start->Connection = xrtWsConnAttach(stream, &start->Config,
        start->Callbacks ? &start->Events : NULL, start->Callbacks);
    return start->Connection != NULL;
}

static bool takeTls(void* stream, void* data)
{
    Attach* start = data;
    start->Connection = xrtWsConnAttachTls(stream, &start->Config,
        start->Callbacks ? &start->Events : NULL, start->Callbacks);
    return start->Connection != NULL;
}

static int attach(XL6XhttpUpgradeSlot* slot, const XL6XwsConnectionConfig* config, xstrview protocol,
    const XL6XwsClientHandlers* handlers, const XL6XhttpCallbackOwner* owner, xwsconn** output,
    bool tls, XL6XhttpStreamConsumer consume)
{
    *output = NULL;
    if (config->Role != XWS_ROLE_CLIENT) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    Attach start = {.Config = xl6XwsNativeConfig(config, protocol)};
    if (wantsEvents(handlers)) {
        start.Callbacks = xrtCalloc(1, sizeof(*start.Callbacks));
        if (!start.Callbacks) return -1;
        start.Callbacks->References = 1;
        if (!prepareEvents(start.Callbacks, handlers, owner, &start.Events)) {
            releaseCallbacks(start.Callbacks);
            return -1;
        }
    }
    if (!xl6XhttpUpgradeConsume(slot, tls, consume, &start)) {
        xerror* cause = xrtTakeError();
        if (start.Callbacks) dropEvents(start.Callbacks);
        if (cause) xrtSetErrorTake(cause);
        else xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    *output = start.Connection;
    return 0;
}

int xl6XwsClientAttachTcp(XL6XhttpUpgradeSlot* slot, const XL6XwsConnectionConfig* config, xstrview protocol,
    const XL6XwsClientHandlers* handlers, const XL6XhttpCallbackOwner* owner, xwsconn** output)
{
    return attach(slot, config, protocol, handlers, owner, output, false, takeTcp);
}

int xl6XwsClientAttachTls(XL6XhttpUpgradeSlot* slot, const XL6XwsConnectionConfig* config, xstrview protocol,
    const XL6XwsClientHandlers* handlers, const XL6XhttpCallbackOwner* owner, xwsconn** output)
{
    return attach(slot, config, protocol, handlers, owner, output, true, takeTls);
}

static void connectDone(xhttpcall* call, xnetresult status, xwsconn* connection, xhttpresponse* response,
    const xerror* error, void* data)
{
    ClientCallbacks* callbacks = data;
    XL6XwsConnectAttempt* attempt = callbacks->Attempt;
    callbacks->Attempt = NULL;
    const bool attached = connection != NULL;
    XL6XwsClientCompletion result = {status, response ? xrtHttpResponseStatus(response) : 0, error};
    xl6_error_result outcome = {true, NULL};
    xl6_error_scope scope = {0};
    if (callbacks->Done && xl6ErrorScopeBegin(&scope)) {
        callbacks->Done(call, &result, callbacks->DoneData);
        outcome = xl6ErrorScopeEnd(&scope);
    } else if (callbacks->Done) {
        outcome = (xl6_error_result){false, xrtTakeError()};
    }
    if (callbacks->Done) (void)callbacks->DoneOwner.Drop(callbacks->DoneOwner.reference.Data);
    if (!outcome.ok) {
        if (!callbacks->CallbackFailed) {
            callbacks->CallbackError = xrtErrorRef(outcome.error);
            callbacks->CallbackFailed = true;
        }
        xl6XwsDropUnpublished(connection);
        connection = NULL;
    }
    attempt->Result = outcome.ok ? status : XNET_RESULT_ERROR;
    attempt->Error = outcome.ok ? xrtErrorRef(error) : outcome.error;
    xrtAtomicPtrStore(&attempt->Connection, connection, XMEMORY_RELEASE);
    xrtAtomicPtrStore(&attempt->Response, response, XMEMORY_RELEASE);
    xrtAtomic32Store(&attempt->Ready, 1, XMEMORY_RELEASE);
    (void)xrtEventSet(&attempt->Finished);
    if (!attached && callbacks->HasEvents) dropEvents(callbacks);
    releaseCallbacks(callbacks);
    releaseAttempt(attempt);
}

static int connect(xhttpclient* client, xstrview url, const xhttprequest* request,
    const XL6XwsClientConfig* config, xstrview protocols, XL6XwsClientDone done, void* doneData,
    const XL6XhttpCallbackOwner* doneOwner, const XL6XwsClientHandlers* handlers,
    const XL6XhttpCallbackOwner* eventOwner, XL6XwsConnectAttempt** output)
{
    *output = NULL;
    XL6XwsConnectAttempt* attempt = prepareAttempt(xrtHttpClientEngine(client));
    if (!attempt) return -1;
    ClientCallbacks* callbacks = xrtCalloc(1, sizeof(*callbacks));
    if (!callbacks) {
        releaseAttempt(attempt);
        return -1;
    }
    if (done && !doneOwner->Hold(doneOwner->reference.Data)) {
        xrtFree(callbacks);
        releaseAttempt(attempt);
        return -1;
    }
    callbacks->References = 1;
    callbacks->Attempt = attempt;
    callbacks->Done = done;
    callbacks->DoneData = doneData;
    if (done) callbacks->DoneOwner = *doneOwner;
    xwsconnevents events = {0};
    if (wantsEvents(handlers)) {
        if (!prepareEvents(callbacks, handlers, eventOwner, &events)) {
            xerror* primary = xrtTakeError();
            if (done) (void)doneOwner->Drop(doneOwner->reference.Data);
            releaseCallbacks(callbacks);
            releaseAttempt(attempt);
            xrtSetErrorTake(primary);
            return -1;
        }
        callbacks->References = 2;
    }

    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    const xwsconnevents* nativeEvents = callbacks->HasEvents ? &events : NULL;
    attempt->References = 2;
    xhttpcall* call = request
        ? xrtWsConnectRequest(client, request, &native, nativeEvents, callbacks, connectDone, callbacks)
        : xrtWsConnect(client, url, &native, nativeEvents, callbacks, connectDone, callbacks);
    if (call) {
        attempt->Call = call;
        *output = attempt;
        return 0;
    }

    xerror* primary = xrtTakeError();
    if (done) (void)doneOwner->Drop(doneOwner->reference.Data);
    if (callbacks->HasEvents) dropEvents(callbacks);
    releaseCallbacks(callbacks);
    releaseAttempt(attempt);
    releaseAttempt(attempt);
    xrtSetErrorTake(primary);
    return -1;
}

int xl6XwsClientConnect(xhttpclient* client, xstrview url, const XL6XwsClientConfig* config,
    xstrview protocols, XL6XwsClientDone done, void* doneData, const XL6XhttpCallbackOwner* doneOwner,
    const XL6XwsClientHandlers* handlers, const XL6XhttpCallbackOwner* eventOwner, XL6XwsConnectAttempt** output)
{
    return connect(client, url, NULL, config, protocols, done, doneData, doneOwner, handlers, eventOwner, output);
}

int xl6XwsClientConnectRequest(xhttpclient* client, const xhttprequest* request,
    const XL6XwsClientConfig* config, xstrview protocols, XL6XwsClientDone done, void* doneData,
    const XL6XhttpCallbackOwner* doneOwner, const XL6XwsClientHandlers* handlers,
    const XL6XhttpCallbackOwner* eventOwner, XL6XwsConnectAttempt** output)
{
    return connect(client, (xstrview){0}, request, config, protocols, done, doneData, doneOwner, handlers,
        eventOwner, output);
}

void xl6XwsConnectDrop(XL6XwsConnectAttempt* attempt)
{
    if (!attempt) return;
    xerror* primary = xrtTakeError();
    if (!xrtAtomic32Load(&attempt->Ready, XMEMORY_ACQUIRE)) (void)xrtHttpCallCancel(attempt->Call);
    releaseAttempt(attempt);
    xrtSetErrorTake(primary);
}

bool xl6XwsConnectCancel(XL6XwsConnectAttempt* attempt)
{
    return xrtHttpCallCancel(attempt->Call);
}

int xl6XwsConnectWait(XL6XwsConnectAttempt* attempt, int64 timeout)
{
    if (!xrtAtomic32Load(&attempt->Ready, XMEMORY_ACQUIRE) && xrtNetEngineCurrent(attempt->Engine)) {
        xrtSetErrorKind(XERR_STATE);
        return XWAIT_ERROR;
    }
    return xrtEventWaitFor(&attempt->Finished, timeout);
}

static bool ready(const XL6XwsConnectAttempt* attempt)
{
    if (xrtAtomic32Load(&attempt->Ready, XMEMORY_ACQUIRE)) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

int xl6XwsConnectResult(const XL6XwsConnectAttempt* attempt, int* output)
{
    if (!ready(attempt)) return -1;
    *output = attempt->Result;
    return 0;
}

bool xl6XwsConnectRaiseCause(const XL6XwsConnectAttempt* attempt)
{
    if (!ready(attempt)) return false;
    if (!attempt->Error) return attempt->Result != XNET_RESULT_ERROR;
    return xl6XwsRaiseError(attempt->Error);
}

int xl6XwsConnectTake(XL6XwsConnectAttempt* attempt, xwsconn** output)
{
    if (!ready(attempt)) return -1;
    *output = xrtAtomicPtrExchange(&attempt->Connection, NULL, XMEMORY_ACQ_REL);
    return 0;
}

int xl6XwsConnectTakeResponse(XL6XwsConnectAttempt* attempt, xhttpresponse** output)
{
    if (!ready(attempt)) return -1;
    *output = xrtAtomicPtrExchange(&attempt->Response, NULL, XMEMORY_ACQ_REL);
    return 0;
}

static bool destroyAttempt(void* raw)
{
    xl6XwsConnectDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XwsConnectAttemptPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-client.connect-attempt", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyAttempt
};
