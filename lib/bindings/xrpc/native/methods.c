#include "xlang_xrpc_methods.h"

static bool dropMethods(void* raw)
{
    xrpcMethodsRelease(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RpcMethodsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrpc.methods",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropMethods,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

/* The immutable index stores only input positions and a native trampoline.
 * Callback/context are scoped to a single synchronous dispatch. */
typedef struct {
    xrpcmethods* Methods;
    XL6RpcMethodCall Call;
    void* User;
} MethodRoute;

/* This pinned xrpcMethodsCall forwards its input pointer unchanged. Keep
 * the request as the first member, so a nested dispatch gets its own route. */
typedef struct {
    xrpcmessage Message;
    const MethodRoute* Route;
} MethodRequest;

static bool invoke(const xrpcmessage* message, xrpcreply* reply, void* slot)
{
    const MethodRequest* request = (const MethodRequest*)message;
    const MethodRoute* route = request->Route;
    int status = route->Call((size_t)(uintptr_t)slot, message, reply, route->User);
    if (status < 0) return xrpcReplyAbort(reply, NULL);
    return status != 0;
}

int xl6RpcMethodsCreate(const xstrview* names, size_t count, const xrpcmethodsconfig* config, xrpcmethods** output)
{
    *output = NULL;
    if (count > SIZE_MAX / sizeof(xrpcmethod) || count > config->MaxMethods) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    xrpcmethod local[32];
    xrpcmethod* entries = count <= 32 ? local : xrtMalloc(count * sizeof(*entries));
    if (!entries) return -1;
    for (size_t i = 0; i < count; ++i) {
        entries[i] = (xrpcmethod){names[i], invoke, (void*)(uintptr_t)i};
    }
    bool ok = xrpcMethodsCreate(count ? entries : NULL, count, config, output);
    if (entries != local) xrtFree(entries);
    return ok ? 0 : -1;
}

int xl6RpcMethodsRetain(xrpcmethods* methods, xrpcmethods** output)
{
    *output = NULL;
    if (!xrpcMethodsRetain(methods)) return -1;
    *output = methods;
    return 0;
}

int xl6RpcMethodsFind(const xrpcmethods* methods, xstrview raw, int64_t* output)
{
    xrpcmethod binding;
    xrpcmethodsstatus status = xrpcMethodsFind(methods, raw, &binding);
    if (status == XRPC_METHODS_ERROR) return 0;
    *output = status == XRPC_METHODS_FOUND ? (int64)(uintptr_t)binding.User : -1;
    return 1;
}

static int routeMessage(const xrpcmessage* message, xrpcreply* reply, void* user)
{
    const MethodRoute* route = user;
    MethodRequest request = {*message, route};
    return xrpcMethodsCall(&request.Message, reply, route->Methods);
}

bool xl6RpcMethodsDispatch(xrpcmethods* methods, XL6RpcDispatcher* dispatcher, xstrview input,
                           const xrpcdispatchconfig* config, XL6RpcMethodCall call, void* user,
                           xrpcdispatchemit emit, void* emitUser)
{
    MethodRoute route = {methods, call, user};
    return xl6RpcDispatch(dispatcher, input, config, routeMessage, &route, emit, emitUser);
}
