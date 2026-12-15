#include "xlang_xrudp_endpoint.h"
#include <__xl_runtime/xl6_native_handle.h>
#include <__xl_runtime/xl6_execution_resource.h>
#include <__xl_runtime/xl6_callback_failure.h>
#include <__xl_runtime/xl_foreign_error.h>
#include <xl_foreign_net.h>

/* A handle owns one atomic XRT reference. It never owns the user's
 * callbacks. The bound I/O operation keeps those until final Close,
 * independently of how many handles were retained or released. */
static bool dropEndpoint(void* raw)
{
    xrtRudpEndpointDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpEndpointPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.endpoint", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropEndpoint, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool dropPeer(void* raw)
{
    xrtRudpPeerDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpPeerPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.peer", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropPeer, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

typedef struct EndpointRegistration {
    XL6RudpHandlers Handlers;
    XL6RudpTrustOwner Owner;
} EndpointRegistration;

static void releaseRegistration(EndpointRegistration* registration)
{
    if (!registration) return;
    (void)registration->Owner.Drop(registration->Owner.reference.Data);
    xrtFree(registration);
}

static void recordCallback(xl6_error_result result)
{
    if (!result.ok) xl6CallbackFailureRecordV1(result);
}

static void onOpen(xrudpendpoint* e, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        h->Open(e, h->Data);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
}

static void onConfirmed(xrudpendpoint* e, xrudppeer* p, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        h->Confirmed(e, p, h->Data);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
}

static void onPeerClose(xrudpendpoint* e, xrudppeer* p, xrudpresult reason, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        h->PeerClose(e, p, reason, h->Data);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
}

static void onClose(xrudpendpoint* e, xrudpresult reason, const xerror* error, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    if (h->Close) {
        xl6_error_scope scope = {0};
        if (xl6ErrorScopeBegin(&scope)) {
            h->Close(e, reason, error, h->Data);
            recordCallback(xl6ErrorScopeEnd(&scope));
        } else recordCallback((xl6_error_result){false, xrtTakeError()});
    }
    releaseRegistration(registration);
}

static void onChanged(xrudpendpoint* e, xrudppeer* p, uint32_t events, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        h->Changed(e, p, events, h->Data);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
}

static void onStreamChanged(xrudpendpoint* e, xrudppeer* p, const xrudpstreamevent* event, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        h->StreamChanged(e, p, event, h->Data);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
}

static bool onTrust(const unsigned char* key, void* data)
{
    EndpointRegistration* registration = data;
    XL6RudpHandlers* h = &registration->Handlers;
    xl6_error_scope scope = {0};
    bool accepted = false;
    if (xl6ErrorScopeBegin(&scope)) {
        accepted = h->Trust(key, XRUDP_KEY_SIZE, h->Data);
        xl6_error_result result = xl6ErrorScopeEnd(&scope);
        if (!result.ok) accepted = false;
        recordCallback(result);
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
    return accepted;
}

int xl6RudpEndpointBind(xvalue* engine, const xnetaddr* local, const XL6RudpEndpointConfig* config,
                         const void* secret, size_t keySize, const void* scope, size_t scopeSize,
                         const void* pin, size_t pinSize, const void* context, size_t contextSize,
                         const XL6RudpHandlers* handlers, const XL6RudpTrustOwner* owner, xrudpendpoint** output)
{
    *output = NULL;
    if (keySize != XRUDP_KEY_SIZE || (scope ? scopeSize != 16 : scopeSize != 0) ||
        (pin ? pinSize != XRUDP_KEY_SIZE : pinSize != 0) || (context ? contextSize != 32 : contextSize != 0))
        return XRUDP_ARGUMENT;

    XL6_NativeHandleAccessV1 access = {0};
    XL6_ExecutionScopeV1 active = {0};
    xvalue* handle = xrtValueObjectGet(engine, XRT_STR_LITERAL("handle"));
    if (!xl6NativeHandleAccessBeginV1(handle, xl6NetEngineHandlePolicyV1Get(),
            XL6_NATIVE_HANDLE_ACCESS_CALL_V1, &access)) return XRUDP_ARGUMENT;
    xrudpresult status = XRUDP_ARGUMENT;
    EndpointRegistration* registration = NULL;
    bool entered = xl6ExecutionResourceEnterV1(access.raw, true, &active);
    xnetworker* worker = entered ? xrtNetEngineCurrent(active.engine) : NULL;
    xrudpendpoint* endpoint = NULL;
    xerror* failure = NULL;
    if (worker) {
        xrudpendpointconfig options = {0};
        options.StaticPrivate = secret;
        options.Scope = scope;
        options.PeerPublic = pin;
        options.ApplicationContext = context;
        options.Session = config->Session;
        options.HandshakeTimeoutUs = config->HandshakeTimeoutUs;
        options.MemoryLimit = config->MemoryLimit;
        options.MaxPeers = config->MaxPeers;
        options.MaxHalfOpen = config->MaxHalfOpen;
        options.HandshakesPerSecond = config->HandshakesPerSecond;
        options.AddressHandshakesPerSecond = config->AddressHandshakesPerSecond;
        options.Listen = config->Listen;
        options.ConnectivityChecks = config->ConnectivityChecks;
        options.ConnectivityTimeoutMs = config->ConnectivityTimeoutMs;
        options.AsyncOperations = config->AsyncOperations;
        options.AsyncBytes = config->AsyncBytes;
        options.SendBatch = config->SendBatch;
        xrudpendpointevents events = {0};
        if (owner) {
            status = XRUDP_NO_MEMORY;
            registration = xrtMalloc(sizeof(*registration));
            if (!registration) goto done;
            if (!owner->Hold(owner->reference.Data)) {
                xrtFree(registration);
                registration = NULL;
                goto done;
            }
            registration->Handlers = *handlers;
            registration->Owner = *owner;
            options.Trust = handlers->Trust ? onTrust : NULL;
            options.TrustContext = registration;
            events.Open = handlers->Open ? onOpen : NULL;
            events.Confirmed = handlers->Confirmed ? onConfirmed : NULL;
            events.PeerClose = handlers->PeerClose ? onPeerClose : NULL;
            events.Close = onClose;
            events.Changed = handlers->Changed ? onChanged : NULL;
            events.StreamChanged = handlers->StreamChanged ? onStreamChanged : NULL;
        }
        status = xrtRudpEndpointBind(worker, local, &options, &events, registration, &endpoint);
    }
done:
    if (status != XRUDP_OK) {
        failure = xrtTakeError();
        releaseRegistration(registration);
    }
    if (entered) xl6ExecutionResourceLeaveV1(&active);
    if (!xl6NativeHandleAccessEndV1(&access)) {
        if (!failure) failure = xrtTakeError();
        else xrtErrorFree(xrtTakeError());
        if (endpoint) {
            if (registration) registration->Handlers.Close = NULL;
            xl6RudpEndpointRollback(endpoint);
        }
        xrtSetErrorTake(failure);
        return XRUDP_ARGUMENT;
    }
    if (failure) xrtSetErrorTake(failure);
    *output = endpoint;
    return (int)status;
}

/* Accepted work owns its callback until the single deferred completion. */
typedef struct DiscoveryRegistration {
    xrudpdiscoveryproc Callback;
    void* User;
    XL6RudpTrustOwner Owner;
} DiscoveryRegistration;

static void finishDiscovery(xrudpendpoint* e, uint64_t id, const xrudpdiscoverystate* state, const xerror* error, void* data)
{
    DiscoveryRegistration* job = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        job->Callback(e, id, state, error, job->User);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
    (void)job->Owner.Drop(job->Owner.reference.Data);
    xrtFree(job);
}

int xl6RudpEndpointDiscover(xrudpendpoint* e, const xnetaddr* server, unsigned int timeout, bool fingerprint,
                            xrudpdiscoveryproc callback, void* user, const XL6RudpTrustOwner* owner, uint64* id)
{
    if (!callback || !owner) return XRUDP_ARGUMENT;
    DiscoveryRegistration* job = xrtMalloc(sizeof(*job));
    if (!job) return XRUDP_NO_MEMORY;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(job);
        return XRUDP_NO_MEMORY;
    }
    *job = (DiscoveryRegistration){callback, user, *owner};
    xrudpresult status = xrtRudpEndpointDiscover(e, server, timeout, fingerprint, finishDiscovery, job, id);
    if (status != XRUDP_OK) {
        (void)owner->Drop(owner->reference.Data);
        xrtFree(job);
    }
    return status;
}

typedef struct PunchRegistration {
    xrudppunchproc Callback;
    void* User;
    XL6RudpTrustOwner Owner;
} PunchRegistration;

static void finishPunch(xrudpendpoint* e, uint64_t id, const xrudppunchstate* state, const xerror* error, void* data)
{
    PunchRegistration* job = data;
    xl6_error_scope scope = {0};
    if (xl6ErrorScopeBegin(&scope)) {
        job->Callback(e, id, state, error, job->User);
        recordCallback(xl6ErrorScopeEnd(&scope));
    } else recordCallback((xl6_error_result){false, xrtTakeError()});
    (void)job->Owner.Drop(job->Owner.reference.Data);
    xrtFree(job);
}

int xl6RudpEndpointPunch(xrudpendpoint* e, const xnetaddr* candidates, size_t count, unsigned int timeout,
                            xrudppunchproc callback, void* user, const XL6RudpTrustOwner* owner, uint64* id)
{
    if (!callback || !owner) return XRUDP_ARGUMENT;
    PunchRegistration* job = xrtMalloc(sizeof(*job));
    if (!job) return XRUDP_NO_MEMORY;
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(job);
        return XRUDP_NO_MEMORY;
    }
    *job = (PunchRegistration){callback, user, *owner};
    xrudpresult status = xrtRudpEndpointPunch(e, candidates, count, timeout, finishPunch, job, id);
    if (status != XRUDP_OK) {
        (void)owner->Drop(owner->reference.Data);
        xrtFree(job);
    }
    return status;
}
