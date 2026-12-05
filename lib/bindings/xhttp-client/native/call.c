#include "xlang_http_upgrade.h"
#include "client_handles.h"
#include <__xl_runtime/xl_foreign_error.h>

typedef struct CallCallbacks {
    XL6XhttpCallHandlers Handlers;
    XL6XhttpCallbackOwner Owner;
    volatile int32 References;
} CallCallbacks;

typedef struct CallSubmission {
    xhttpcalloptions Options;
    XL6_NativeHandleAccessV1 Proxy, Cancel;
} CallSubmission;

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
    xl6XhttpUpgradeAbortTcp(completion.Tcp);
    xl6XhttpUpgradeAbortTls(completion.Tls);
    xrtSetErrorTake(primary);
    dropCallbacks(callbacks);
}

static CallCallbacks* prepareSubmission(CallSubmission* submission, const XL6XhttpCallOptions* options,
    xvalue* proxy, xvalue* cancel, const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition)
{
    xhttpcalloptions* native = &submission->Options;
    xl6XhttpCallNativeOptions(options, target, native);
    native->Cookies.PartitionKey = (xstrview){(const char*)cookiePartition.Data, cookiePartition.Size};
    native->Cache.PartitionKey = (xstrview){(const char*)cachePartition.Data, cachePartition.Size};
    if (!xl6XhttpBorrowOptional(proxy, xl6NetProxyHandlePolicyV1Get(), &submission->Proxy) ||
        !xl6XhttpBorrowOptional(cancel, xl6CancellationTokenHandlePolicyV1Get(), &submission->Cancel))
        return NULL;
    native->Proxy.Proxy = submission->Proxy.raw;
    native->Cancel = submission->Cancel.raw;

    CallCallbacks* callbacks = xrtMalloc(sizeof(*callbacks));
    if (!callbacks) return NULL;
    *callbacks = (CallCallbacks){*handlers, *owner, 1};
    if (!owner->Hold(owner->reference.Data)) {
        xrtFree(callbacks);
        return NULL;
    }
    native->Events = (xhttpcallevents){
        .Informational = handlers->Informational ? informational : NULL,
        .Headers = handlers->Headers ? headers : NULL,
        .Body = handlers->Body ? body : NULL,
        .Data = callbacks
    };
    return callbacks;
}

static int finishSubmission(CallSubmission* submission, CallCallbacks* callbacks, xhttpcall** output)
{
    if (callbacks) dropCallbacks(callbacks);
    xerror* primary = *output ? NULL : xrtTakeError();
    bool released = xl6XhttpReleaseOptional(&submission->Cancel);
    released = xl6XhttpReleaseOptional(&submission->Proxy) && released;
    if (!released && *output) {
        primary = xrtTakeError();
        (void)xrtHttpCallCancel(*output);
        xrtHttpCallDestroy(*output);
        *output = NULL;
    }
    if (primary) xrtSetErrorTake(primary);
    return *output ? 0 : -1;
}

int xl6XhttpClientSubmit(xhttpclient* client, const xhttprequest* request, const XL6XhttpCallOptions* options,
    xvalue* proxy, xvalue* cancel, const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition, xhttpcall** output)
{
    CallSubmission submission = {0};
    CallCallbacks* callbacks = prepareSubmission(&submission, options, proxy, cancel, handlers, owner,
        target, cookiePartition, cachePartition);
    *output = callbacks ? xrtHttpClientDo(client, request, &submission.Options, done, callbacks) : NULL;
    /* On success Done may already have retired the bridge on the Worker. */
    return finishSubmission(&submission, *output ? NULL : callbacks, output);
}

int xl6XhttpClientGet(xhttpclient* client, xstrview url, const XL6XhttpCallOptions* options,
    xvalue* proxy, xvalue* cancel, const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition, xhttpcall** output)
{
    CallSubmission submission = {0};
    CallCallbacks* callbacks = prepareSubmission(&submission, options, proxy, cancel, handlers, owner,
        target, cookiePartition, cachePartition);
    *output = callbacks ? xrtHttpClientGet(client, url, &submission.Options, done, callbacks) : NULL;
    return finishSubmission(&submission, *output ? NULL : callbacks, output);
}

int xl6XhttpClientPost(xhttpclient* client, xstrview url, xbytesview body, xstrview contentType,
    const XL6XhttpCallOptions* options, xvalue* proxy, xvalue* cancel,
    const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition, xhttpcall** output)
{
    CallSubmission submission = {0};
    CallCallbacks* callbacks = prepareSubmission(&submission, options, proxy, cancel, handlers, owner,
        target, cookiePartition, cachePartition);
    *output = callbacks ? xrtHttpClientPost(client, url, body, contentType, &submission.Options, done, callbacks) : NULL;
    return finishSubmission(&submission, *output ? NULL : callbacks, output);
}

int xl6XhttpClientSendBytes(xhttpclient* client, xstrview method, xstrview url, xbytesview body, xstrview contentType,
    const XL6XhttpCallOptions* options, xvalue* proxy, xvalue* cancel,
    const XL6XhttpCallHandlers* handlers, const XL6XhttpCallbackOwner* owner,
    xstrview target, xbytesview cookiePartition, xbytesview cachePartition, xhttpcall** output)
{
    CallSubmission submission = {0};
    CallCallbacks* callbacks = prepareSubmission(&submission, options, proxy, cancel, handlers, owner,
        target, cookiePartition, cachePartition);
    *output = callbacks
        ? xrtHttpClientSendBytes(client, method, url, body, contentType, &submission.Options, done, callbacks) : NULL;
    return finishSubmission(&submission, *output ? NULL : callbacks, output);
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
