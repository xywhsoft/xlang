#include "xlang_xrpc_duplex.h"

/* The owner alone receives messages, drives the endpoint and owns the closure.
 * Senders share a revocable borrow, never a reference to that closure. */
struct XL6RpcDuplex {
    xrpcduplex* Native;
    XL6RpcWakeSignal* Signal;
    XL6RpcJobHandler Handler;
    void* User;
    XL6RpcJobOwner Owner;
    XL6RpcSender* Sender;
    uint64 Token;
    xerror* Diagnostic;
    bool InRequest, Invoked;
};

struct XL6RpcSender {
    xatomic32 References;
    xatomic32 Active; /* UINT32_MAX permanently excludes new calls after Destroy. */
    xrpcduplex* Native;
};

static bool failState(void)
{
    xrtSetErrorInfo(XERR_STATE, "xrt.rpc", XRPC_DUPLEX_STATE, "RPC endpoint unavailable or in use");
    return false;
}

static xrpcduplex* enterSender(XL6RpcSender* sender)
{
    uint32 active = xrtAtomic32Load(&sender->Active, XMEMORY_ACQUIRE);
    while (active < UINT32_MAX - 1) {
        if (xrtAtomic32CompareExchange(&sender->Active, &active, active + 1,
                XMEMORY_ACQ_REL, XMEMORY_ACQUIRE)) return sender->Native;
    }
    failState();
    return NULL;
}

static void leaveSender(XL6RpcSender* sender)
{
    xrtAtomic32FetchSub(&sender->Active, 1, XMEMORY_RELEASE);
}

void xl6RpcSenderDrop(XL6RpcSender* sender)
{
    if (xrtAtomic32FetchSub(&sender->References, 1, XMEMORY_ACQ_REL) == 1) xrtFree(sender);
}

static bool destroySender(void* raw)
{
    xl6RpcSenderDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcSenderPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.sender", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroySender, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

int xl6RpcDuplexSender(XL6RpcDuplex* endpoint, XL6RpcSender** output)
{
    *output = NULL;
    XL6RpcSender* sender = endpoint->Sender;
    if (!sender) {
        sender = xrtMalloc(sizeof(*sender));
        if (!sender) return -1;
        xrtAtomic32Init(&sender->References, 1);
        xrtAtomic32Init(&sender->Active, 0);
        sender->Native = endpoint->Native;
        endpoint->Sender = sender;
    }
    uint32 refs = xrtAtomic32Load(&sender->References, XMEMORY_RELAXED);
    while (refs != UINT32_MAX) {
        if (xrtAtomic32CompareExchange(&sender->References, &refs, refs + 1,
                XMEMORY_RELAXED, XMEMORY_RELAXED)) {
            *output = sender;
            return 0;
        }
    }
    xrtSetErrorKind(XERR_RANGE);
    return -1;
}

static bool destroyOutput(void* raw)
{
    xrpcDuplexOutputRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcOutputPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.output", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyOutput, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static void wakeOwner(void* raw)
{
    const XL6RpcDuplex* endpoint = raw;
    xl6RpcWakeSignalSet(endpoint->Signal);
}

static bool onRequest(uint64 token, xstrview input, xbytesview context, const xrpcdocument* document,
                      const xrpcmessage* messages, void* raw)
{
    XL6RpcDuplex* endpoint = raw;
    const XL6RpcJob job = {token, input, context, document, messages};
    /* A malformed document is still a real job. Do not let the parser's
     * diagnostic shadow an exception raised by its handler. */
    if (!document) endpoint->Diagnostic = xrtTakeError();
    endpoint->Invoked = endpoint->InRequest = true;
    bool accepted = endpoint->Handler(&job, endpoint->User);
    endpoint->InRequest = false;
    return accepted;
}

static bool traceEndpoint(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6RpcDuplex* endpoint = raw;
    return !endpoint->Handler || visit(endpoint->Owner.reference, context);
}

/* No callback or cancellation can reach User after native destruction. */
static void releaseEndpoint(XL6RpcDuplex* endpoint)
{
    xrtErrorFree(endpoint->Diagnostic);
    if (endpoint->Sender) xl6RpcSenderDrop(endpoint->Sender);
    if (endpoint->Signal) xl6RpcWakeSignalDrop(endpoint->Signal);
    if (endpoint->Handler) (void)endpoint->Owner.Drop(endpoint->Owner.reference.Data);
    xrtFree(endpoint);
}

static int createEndpoint(const XL6RpcDuplexConfig* source, XL6RpcJobHandler handler, void* user,
                          const XL6RpcJobOwner* owner, XL6RpcWakeSignal* signal, XL6RpcDuplex** output)
{
    *output = NULL;
    xrpcduplexconfig config;
    if (source) memcpy(&config, source, sizeof(*source));
    else if (!xrpcDuplexConfigInit(&config)) return -1;
    XL6RpcDuplex* endpoint = xrtCalloc(1, sizeof(*endpoint));
    if (!endpoint) return -1;
    if (handler) {
        if (!owner || !owner->Hold || !owner->Drop || !owner->Hold(owner->reference.Data)) goto rollback;
        endpoint->Handler = handler;
        endpoint->User = user;
        endpoint->Owner = *owner;
    }
    if (signal && !xl6RpcWakeSignalRetain(signal)) goto rollback;
    endpoint->Signal = signal;
    config.OnRequest = handler ? onRequest : NULL;
    config.Wake = signal ? wakeOwner : NULL;
    config.User = endpoint;
    if (!xrpcDuplexCreate(&config, &endpoint->Native)) goto rollback;
    *output = endpoint;
    return 0;
rollback: {
        xerror* primary = xrtTakeError();
        releaseEndpoint(endpoint);
        if (primary) xrtSetErrorTake(primary);
        return -1;
    }
}

int xl6RpcDuplexCreate(const XL6RpcDuplexConfig* source, XL6RpcWakeSignal* signal, XL6RpcDuplex** output)
{
    return createEndpoint(source, NULL, NULL, NULL, signal, output);
}

int xl6RpcDuplexHost(const XL6RpcDuplexConfig* source, XL6RpcJobHandler handler, void* user,
                     const XL6RpcJobOwner* owner, XL6RpcWakeSignal* signal, XL6RpcDuplex** output)
{
    return createEndpoint(source, handler, user, owner, signal, output);
}

static bool excludeSenders(XL6RpcDuplex* endpoint)
{
    uint32 idle = 0;
    return !endpoint->Sender || xrtAtomic32CompareExchange(&endpoint->Sender->Active, &idle, UINT32_MAX,
                                                          XMEMORY_ACQ_REL, XMEMORY_ACQUIRE);
}

static bool destroyNative(XL6RpcDuplex* endpoint)
{
    if (!xrpcDuplexDestroy(endpoint->Native)) return false;
    endpoint->Native = NULL;
    return true;
}

/* Explicit Destroy never drives Step. Refusal leaves the same owner usable. */
bool xl6RpcDuplexTryDestroy(XL6RpcDuplex* endpoint)
{
    bool excluded = excludeSenders(endpoint);
    bool consumed = excluded ? destroyNative(endpoint) : failState();
    if (!consumed && excluded && endpoint->Sender)
        xrtAtomic32Store(&endpoint->Sender->Active, 0, XMEMORY_RELEASE);
    return consumed;
}

/* An abandoned or unadopted owner has nobody left to perform close duties.
 * Never block on a submitting thread or a captured cancellation tail. */
static bool retireEndpoint(void* raw)
{
    XL6RpcDuplex* endpoint = raw;
    if (endpoint->Native) {
        if (endpoint->Sender && xrtAtomic32Load(&endpoint->Sender->Active, XMEMORY_ACQUIRE) != UINT32_MAX &&
                !excludeSenders(endpoint)) return false;
        if (!xrpcDuplexClose(endpoint->Native, XRPC_CALL_CLOSED)) return false;
        xrpcduplexinfo info = {.Size = sizeof(info)};
        for (;;) {
            if (!xrpcDuplexInfo(endpoint->Native, &info)) return false;
            if (info.Drained) break;
            if (!info.More || !xrpcDuplexStep(endpoint->Native)) return false;
        }
        if (!destroyNative(endpoint)) return false;
    }
    releaseEndpoint(endpoint);
    return true;
}

void xl6RpcDuplexDrop(XL6RpcDuplex* endpoint) { (void)retireEndpoint(endpoint); }

const XL6_ForeignViewDescriptorV1 xl6RpcDuplexPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.duplex", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = retireEndpoint, .DestroyUnadopted = retireEndpoint,
    .TraceRaw = traceEndpoint, .flags = XL6_FOREIGN_VIEW_DESTROY_REPORTS_FAILURE
};

static int submitCall(xrpcduplex* native, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    if (!xl6RpcCallFutureReserve(slot)) return XRPC_DUPLEX_ERROR;
    xfuture* future = NULL;
    int status = xrpcDuplexCall(native, method, params, timeout, &future);
    if (status == XRPC_DUPLEX_ACCEPTED) xl6RpcCallFuturePublish(slot, false, future);
    else xl6RpcCallFutureRollback(slot);
    return status;
}

int xl6RpcDuplexCall(XL6RpcDuplex* endpoint, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    return submitCall(endpoint->Native, method, params, timeout, slot);
}

int xl6RpcSenderCall(XL6RpcSender* sender, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    xrpcduplex* native = enterSender(sender);
    if (!native) return XRPC_DUPLEX_ERROR;
    int status = submitCall(native, method, params, timeout, slot);
    leaveSender(sender);
    return status;
}

static int submitNotify(xrpcduplex* native, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    if (!xl6RpcCallFutureReserve(slot)) return XRPC_DUPLEX_ERROR;
    xfuture* future = NULL;
    int status = xrpcDuplexNotify(native, method, params, timeout, &future);
    if (status == XRPC_DUPLEX_ACCEPTED) xl6RpcCallFuturePublish(slot, false, future);
    else xl6RpcCallFutureRollback(slot);
    return status;
}

int xl6RpcDuplexNotify(XL6RpcDuplex* endpoint, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    return submitNotify(endpoint->Native, method, params, timeout, slot);
}

int xl6RpcSenderNotify(XL6RpcSender* sender, xstrview method, xstrview params,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    xrpcduplex* native = enterSender(sender);
    if (!native) return XRPC_DUPLEX_ERROR;
    int status = submitNotify(native, method, params, timeout, slot);
    leaveSender(sender);
    return status;
}

static int submitBatch(xrpcduplex* native, const xrpcduplexitem* items, size_t count,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    if (!xl6RpcCallFutureReserve(slot)) return XRPC_DUPLEX_ERROR;
    xfuture* future = NULL;
    int status = xrpcDuplexBatch(native, items, count, timeout, &future);
    if (status == XRPC_DUPLEX_ACCEPTED) xl6RpcCallFuturePublish(slot, true, future);
    else xl6RpcCallFutureRollback(slot);
    return status;
}

int xl6RpcDuplexBatch(XL6RpcDuplex* endpoint, const xrpcduplexitem* items, size_t count,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    return submitBatch(endpoint->Native, items, count, timeout, slot);
}

int xl6RpcSenderBatch(XL6RpcSender* sender, const xrpcduplexitem* items, size_t count,
                      int64 timeout, XL6RpcCallFuture* slot)
{
    xrpcduplex* native = enterSender(sender);
    if (!native) return XRPC_DUPLEX_ERROR;
    int status = submitBatch(native, items, count, timeout, slot);
    leaveSender(sender);
    return status;
}

bool xl6RpcSenderClose(XL6RpcSender* sender, unsigned int reason)
{
    xrpcduplex* native = enterSender(sender);
    if (!native) return false;
    bool ok = xrpcDuplexClose(native, (xrpccallstatus)reason);
    leaveSender(sender);
    return ok;
}

bool xl6RpcDuplexClose(XL6RpcDuplex* endpoint, unsigned int reason)
{
    return xrpcDuplexClose(endpoint->Native, (xrpccallstatus)reason);
}

bool xl6RpcDuplexStep(XL6RpcDuplex* endpoint)
{
    return xrpcDuplexStep(endpoint->Native);
}

int xl6RpcDuplexNext(XL6RpcDuplex* endpoint, xrpcduplexoutput** output)
{
    *output = NULL;
    int status = xrpcDuplexNext(endpoint->Native, output, &endpoint->Token);
    return status < 0 ? -1 : 0;
}

uint64 xl6RpcDuplexToken(XL6RpcDuplex* endpoint) { return endpoint->Token; }

bool xl6RpcDuplexStarted(XL6RpcDuplex* endpoint, uint64 token)
{
    return xrpcDuplexStarted(endpoint->Native, token);
}

bool xl6RpcDuplexSent(XL6RpcDuplex* endpoint, uint64 token)
{
    return xrpcDuplexSent(endpoint->Native, token);
}

int xl6RpcDuplexReceive(XL6RpcDuplex* endpoint, xstrview input, xbytesview context)
{
    if (endpoint->InRequest) return xrpcDuplexReceive(endpoint->Native, input, context);
    xrtErrorFree(endpoint->Diagnostic);
    endpoint->Diagnostic = NULL;
    endpoint->Invoked = false;
    int status = xrpcDuplexReceive(endpoint->Native, input, context);
    if (!endpoint->Invoked && (status == XRPC_DUPLEX_PROTOCOL || status == XRPC_DUPLEX_OVERLOADED))
        endpoint->Diagnostic = xrtTakeError();
    return status;
}

bool xl6RpcDuplexRaiseDiagnostic(XL6RpcDuplex* endpoint)
{
    if (!endpoint->Diagnostic) return true;
    xrtSetError(endpoint->Diagnostic);
    return false;
}

int xl6RpcDuplexReply(XL6RpcDuplex* endpoint, uint64 token, xstrview reply)
{
    return xrpcDuplexReply(endpoint->Native, token, reply);
}

int xl6RpcDuplexInfo(XL6RpcDuplex* endpoint, xrpcduplexinfo* info)
{
    return xrpcDuplexInfo(endpoint->Native, info);
}
