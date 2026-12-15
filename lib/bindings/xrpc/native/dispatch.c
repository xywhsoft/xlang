#include "xlang_xrpc_dispatch.h"

struct XL6RpcDispatcher {
    size_t Capacity;
    bool Active;
    xrpcdispatchinfo Info;
    xrpcmessage Scratch[];
};

static bool dropDiagnostic(void* raw)
{
    xrtErrorFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcDiagnosticPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.diagnostic",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropDiagnostic,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool dropDispatcher(void* raw)
{
    xl6RpcDispatcherFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcDispatcherPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.dispatcher",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropDispatcher
};

int xl6RpcDispatcherAllocate(size_t capacity, XL6RpcDispatcher** output)
{
    *output = NULL;
    if (!capacity || capacity > (SIZE_MAX - sizeof(XL6RpcDispatcher)) / sizeof(xrpcmessage)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6RpcDispatcher* dispatcher = xrtMalloc(sizeof(*dispatcher) + capacity * sizeof(xrpcmessage));
    if (!dispatcher) return -1;
    *dispatcher = (XL6RpcDispatcher){.Capacity = capacity, .Info = {.Size = sizeof(xrpcdispatchinfo)}};
    *output = dispatcher;
    return 0;
}

void xl6RpcDispatcherFree(XL6RpcDispatcher* dispatcher)
{
    xrtFree(dispatcher);
}

typedef struct {
    XL6RpcDispatchCall Call;
    void* User;
} DispatchHandler;

/* Native false asks dispatch to produce "Method not found". The generated
 * thunk reserves a negative result for a failed callback. Stop the batch
 * before the engine can emit a protocol error or invoke another method. */
static bool handleRequest(const xrpcmessage* message, xrpcreply* reply, void* user)
{
    DispatchHandler* handler = user;
    int status = handler->Call(message, reply, handler->User);
    if (status < 0) return xrpcReplyAbort(reply, NULL);
    return status != 0;
}

bool xl6RpcDispatch(XL6RpcDispatcher* dispatcher, xstrview input, const xrpcdispatchconfig* config,
                    XL6RpcDispatchCall call, void* callUser, xrpcdispatchemit emit, void* emitUser)
{
    if (dispatcher->Active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    DispatchHandler handler = {call, callUser};
    dispatcher->Active = true;
    bool ok = xrpcDispatch(input, config, dispatcher->Scratch, dispatcher->Capacity,
                           call ? handleRequest : NULL, call ? &handler : NULL,
                           emit, emitUser, &dispatcher->Info);
    dispatcher->Active = false;
    return ok;
}

void xl6RpcDispatchInfo(XL6RpcDispatcher* dispatcher, xrpcdispatchinfo* output)
{
    *output = dispatcher->Info;
}
