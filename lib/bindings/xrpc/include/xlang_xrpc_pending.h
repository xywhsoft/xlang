#ifndef XLANG_XRPC_PENDING_H
#define XLANG_XRPC_PENDING_H

#include "xlang_xrpc.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* XRT only stores and returns the borrowed User value. The language passes
 * an opaque machine-word cookie, never a pointer into a managed object. */
typedef struct XL6RpcPendingCall {
    xrpcpendingtoken Token;
    uint64 Deadline;
    size_t User;
} XL6RpcPendingCall;

typedef struct XL6RpcPendingResolution {
    unsigned int Status;
    XL6RpcPendingCall Call;
} XL6RpcPendingResolution;

struct XL6RpcResolutions {
    size_t Capacity, Count;
    xrpcpendingresolution Items[];
};
typedef struct XL6RpcResolutions XL6RpcResolutions;
extern const XL6_ForeignViewDescriptorV1 xl6RpcPendingPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcResolutionsPolicy;
int xl6RpcResolutionsAllocate(size_t, XL6RpcResolutions**);
void xl6RpcResolutionsFree(XL6RpcResolutions*);
size_t xl6RpcResolutionsCount(XL6RpcResolutions*);
int xl6RpcResolutionsGet(XL6RpcResolutions*, size_t, XL6RpcPendingResolution*);
bool xl6RpcPendingTakeBatch(xrpcpending*, const xstrview*, size_t, XL6RpcResolutions*);

static inline int xl6RpcPendingConfigInit(xrpcpendingconfig* config)
{
    return xrpcPendingConfigInit(config);
}

static inline int xl6RpcPendingCreate(const xrpcpendingconfig* config, xrpcpending** output)
{
    return xrpcPendingCreate(config, output) ? 0 : -1;
}

static inline int xl6RpcPendingInfo(xrpcpending* table, xrpcpendinginfo* info)
{
    return xrpcPendingInfo(table, info);
}

static inline int xl6RpcPendingInsert(xrpcpending* table, xstrview id, uint64 deadline, size_t user,
                                      int* status, xrpcpendingtoken* token)
{
    *token = (xrpcpendingtoken){0};
    *status = xrpcPendingInsert(table, id, deadline, (ptr)(uintptr_t)user, token);
    return *status != XRPC_PENDING_ERROR;
}

static inline XL6RpcPendingCall xl6RpcCallValue(const xrpcpendingcall* call)
{
    return (XL6RpcPendingCall){call->Token, call->Deadline, (size_t)(uintptr_t)call->User};
}

static inline int xl6RpcPendingTakeId(xrpcpending* table, xstrview id, int* status, XL6RpcPendingCall* out)
{
    xrpcpendingcall call = {0};
    *status = xrpcPendingTakeId(table, id, &call);
    *out = xl6RpcCallValue(&call);
    return *status != XRPC_PENDING_ERROR;
}

static inline int xl6RpcPendingTakeToken(xrpcpending* table, xrpcpendingtoken token, int* status, XL6RpcPendingCall* out)
{
    xrpcpendingcall call = {0};
    *status = xrpcPendingTakeToken(table, token, &call);
    *out = xl6RpcCallValue(&call);
    return *status != XRPC_PENDING_ERROR;
}

static inline int xl6RpcPendingExpire(xrpcpending* table, uint64 now, int* status, XL6RpcPendingCall* out)
{
    xrpcpendingcall call = {0};
    *status = xrpcPendingExpire(table, now, &call);
    *out = xl6RpcCallValue(&call);
    return *status != XRPC_PENDING_ERROR;
}

static inline int xl6RpcPendingTakeFirst(xrpcpending* table, int* status, XL6RpcPendingCall* out)
{
    xrpcpendingcall call = {0};
    *status = xrpcPendingTakeFirst(table, &call);
    *out = xl6RpcCallValue(&call);
    return *status != XRPC_PENDING_ERROR;
}

#endif
