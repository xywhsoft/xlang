#ifndef XLANG_XRPC_METHODS_H
#define XLANG_XRPC_METHODS_H
#include "xlang_xrpc_dispatch.h"

extern const XL6_ForeignViewDescriptorV1 xl6RpcMethodsPolicy;
typedef int (*XL6RpcMethodCall)(size_t, const xrpcmessage*, xrpcreply*, void*);

static inline int xl6RpcMethodsConfigInit(xrpcmethodsconfig* config)
{
    return xrpcMethodsConfigInit(config);
}

static inline int xl6RpcMethodsInfo(const xrpcmethods* methods, xrpcmethodsinfo* info)
{
    info->Size = sizeof(*info);
    return xrpcMethodsInfo(methods, info);
}

int xl6RpcMethodsCreate(const xstrview*, size_t, const xrpcmethodsconfig*, xrpcmethods**);
int xl6RpcMethodsRetain(xrpcmethods*, xrpcmethods**);
int xl6RpcMethodsFind(const xrpcmethods*, xstrview, int64_t*);
bool xl6RpcMethodsDispatch(xrpcmethods*, XL6RpcDispatcher*, xstrview, const xrpcdispatchconfig*,
                           XL6RpcMethodCall, void*, xrpcdispatchemit, void*);
#endif
