#include "xlang_http_call.h"
#include "client_handles.h"
#include <__xl_runtime/xl_foreign_error.h>

typedef struct CallCallbacks {
    XL6XhttpCallHandlers Handlers;
    XL6XhttpCallbackOwner Owner;
    volatile int32 References;
} CallCallbacks;

struct XL6XhttpResponseSlot {
    xatomicptr Response;
};

int xl6XhttpResponseSlotOpen(XL6XhttpResponseSlot** output)
{
    *output = xrtMalloc(sizeof(**output));
    if (!*output) return -1;
    xrtAtomicPtrInit(&(*output)->Response, NULL);
    return 0;
}

void xl6XhttpResponseSlotDrop(XL6XhttpResponseSlot* slot)
{
    xrtHttpResponseDestroy(xrtAtomicPtrLoad(&slot->Response, XMEMORY_ACQUIRE));
    xrtFree(slot);
}

int xl6XhttpResponseSlotTake(XL6XhttpResponseSlot* slot, xhttpresponse** output)
{
    *output = xrtAtomicPtrExchange(&slot->Response, NULL, XMEMORY_ACQ_REL);
    return 0;
}

bool xl6XhttpCallTransferResponse(XL6XhttpCallCompletion* completion, XL6XhttpResponseSlot* slot)
{
    if (!completion->Response) return false;
    void* empty = NULL;
    if (!xrtAtomicPtrCompareExchange(&slot->Response, &empty, completion->Response,
            XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) return false;
    completion->Response = NULL;
    return true;
}

static void dropCallbacks(CallCallbacks* callbacks)
{
    if (xrtRefRelease(&callbacks->References) != 0) return;
    xerror* primary = xrtTakeError();
    (void)callbacks->Owner.Drop(callbacks->Owner.reference.Data);
    xrtFree(callbacks);
    if (primary) xrtSetErrorTake(primary);
}

static bool decision(CallCallbacks* callbacks, xl6_error_scope* scope, bool accepted)
{
    xl6_error_result outcome = xl6ErrorScopeEnd(scope);
    if (!outcome.ok) xrtSetErrorTake(outcome.error);
    dropCallbacks(callbacks);
    return accepted && outcome.ok;
}

static bool informational(xhttpcall* call, const xhttpresponse* response, void* data)
{
    CallCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&callbacks->References);
    bool accepted = callbacks->Handlers.Informational(call, response, callbacks->Handlers.Data);
    return decision(callbacks, &scope, accepted);
}

static bool headers(xhttpcall* call, const xhttpresponse* response, void* data)
{
    CallCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&callbacks->References);
    bool accepted = callbacks->Handlers.Headers(call, response, callbacks->Handlers.Data);
    return decision(callbacks, &scope, accepted);
}

static bool body(xhttpcall* call, const xhttpresponse* response, xbytesview bytes, void* data)
{
    CallCallbacks* callbacks = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    xrtRefRetain(&callbacks->References);
    bool accepted = callbacks->Handlers.Body(call, response, &bytes, callbacks->Handlers.Data);
    return decision(callbacks, &scope, accepted);
}

static void done(xhttpcall* call, const xhttpcallresult* result, void* data)
{
    CallCallbacks* callbacks = data;
    XL6XhttpCallCompletion completion = {result, result->Response, result->Tcp, result->Tls};
    callbacks->Handlers.Done(call, &completion, callbacks->Handlers.Data);
    xerror* primary = xrtTakeError();
    xrtHttpResponseDestroy(completion.Response);
    if (completion.Tcp) {
        (void)xrtNetStreamAbort(completion.Tcp);
        xrtNetStreamDestroy(completion.Tcp);
    }
    if (completion.Tls) {
        (void)xrtTlsStreamAbort(completion.Tls);
        xrtTlsStreamDestroy(completion.Tls);
    }
    xrtSetErrorTake(primary);
    dropCallbacks(callbacks);
}

static xhttpcall* submit(xhttpclient* client, const xhttprequest* request, xhttpcalloptions* options,
    const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner)
{
    CallCallbacks* callbacks = xrtMalloc(sizeof(*callbacks));
    if (!callbacks) return NULL;
    *callbacks = (CallCallbacks){*handlers, *owner, 1};
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(callbacks);
        return NULL;
    }
    options->Events = (xhttpcallevents){
        .Informational = handlers->Informational ? informational : NULL,
        .Headers = handlers->Headers ? headers : NULL,
        .Body = handlers->Body ? body : NULL,
        .Data = callbacks
    };
    /* A successful submission transfers the bridge to the Worker. Done may
       finish before the caller has received its own native Call reference. */
    xhttpcall* call = xrtHttpClientDo(client, request, options, done, callbacks);
    if (!call) dropCallbacks(callbacks);
    return call;
}

int xl6XhttpClientSubmit(xhttpclient* client, const xhttprequest* request, const XL6XhttpCallOptions* options,
    xvalue* proxy, xvalue* cancel, const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition, xhttpcall** output)
{
    *output = NULL;
    xhttpcalloptions native;
    xl6XhttpCallNativeOptions(options, target, &native);
    native.Cookies.PartitionKey = (xstrview){(const char*)cookiePartition.Data, cookiePartition.Size};
    native.Cache.PartitionKey = (xstrview){(const char*)cachePartition.Data, cachePartition.Size};
    XL6_NativeHandleAccessV1 proxyAccess = {0}, cancelAccess = {0};
    if (!xl6XhttpBorrowOptional(proxy, xl6NetProxyHandlePolicyV1Get(), &proxyAccess)) return -1;
    if (xl6XhttpBorrowOptional(cancel, xl6CancellationTokenHandlePolicyV1Get(), &cancelAccess)) {
        native.Proxy.Proxy = proxyAccess.raw;
        native.Cancel = cancelAccess.raw;
        *output = submit(client, request, &native, handlers, owner);
    }
    xerror* primary = *output ? NULL : xrtTakeError();
    bool released = xl6XhttpReleaseOptional(&cancelAccess);
    released = xl6XhttpReleaseOptional(&proxyAccess) && released;
    if (!released && *output) {
        primary = xrtTakeError();
        (void)xrtHttpCallCancel(*output);
        xrtHttpCallDestroy(*output);
        *output = NULL;
    }
    if (primary) xrtSetErrorTake(primary);
    return *output ? 0 : -1;
}

static bool destroyCall(void* raw)
{
    xrtHttpCallDestroy(raw);
    return true;
}

static bool destroyResponseSlot(void* raw)
{
    xl6XhttpResponseSlotDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpCallPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.call", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyCall
};
const XL6_ForeignViewDescriptorV1 xl6XhttpResponseSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-client.response-slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyResponseSlot, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
