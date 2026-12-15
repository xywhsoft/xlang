#ifndef XLANG_XRPC_DISPATCH_H
#define XLANG_XRPC_DISPATCH_H

#include "xlang_xrpc_decode.h"

typedef struct XL6RpcDispatcher XL6RpcDispatcher;
extern const XL6_ForeignViewDescriptorV1 xl6RpcDispatcherPolicy;

int xl6RpcDispatcherAllocate(size_t, XL6RpcDispatcher**);
void xl6RpcDispatcherFree(XL6RpcDispatcher*);
typedef int (*XL6RpcDispatchCall)(const xrpcmessage*, xrpcreply*, void*);
bool xl6RpcDispatch(XL6RpcDispatcher*, xstrview, const xrpcdispatchconfig*, XL6RpcDispatchCall, void*,
                    xrpcdispatchemit, void*);
void xl6RpcDispatchInfo(XL6RpcDispatcher*, xrpcdispatchinfo*);

static inline int xl6RpcDispatchConfigInit(xrpcdispatchconfig* config)
{
    return xrpcDispatchConfigInit(config);
}

extern const XL6_ForeignViewDescriptorV1 xl6RpcDiagnosticPolicy;

static inline int xl6RpcDiagnosticCreate(xstrview domain, int code, xstrview message, xerror** value)
{
    xerrordescview desc = {.Kind = XERR_STATE, .Code = code, .Domain = domain, .Message = message};
    *value = xrtErrorBuildView(&desc);
    return *value ? 0 : -1;
}

static inline bool xl6RpcReplyAbort(xrpcreply* reply)
{
    return xrpcReplyAbort(reply, NULL);
}

static inline bool xl6RpcReplyAbortError(xrpcreply* reply, xerror* cause)
{
    return xrpcReplyAbort(reply, cause);
}

static inline bool xl6RpcReplyError(xrpcreply* reply, xstrview code, xstrview message)
{
    return xrpcReplyError(reply, code, message, (xstrview){0});
}

static inline void xl6RpcRequestMessage(const xrpcmessage* request, XL6RpcMessage* output)
{
    *output = xl6RpcProjectMessage(request->Wire, request);
}

static inline xstrview xl6RpcRequestWire(const xrpcmessage* request) { return request->Wire; }
static inline xstrview xl6RpcRequestId(const xrpcmessage* request) { return request->Id.Raw; }
static inline xstrview xl6RpcRequestMethod(const xrpcmessage* request) { return request->Method.Raw; }
static inline xstrview xl6RpcRequestParams(const xrpcmessage* request) { return request->Params.Raw; }

static inline xstrview xl6RpcOutgoingId(const xrpcoutgoing* item) { return item->Id; }
static inline xstrview xl6RpcOutgoingResult(const xrpcoutgoing* item) { return item->Result; }
static inline xstrview xl6RpcOutgoingErrorCode(const xrpcoutgoing* item) { return item->ErrorCode; }
static inline xstrview xl6RpcOutgoingErrorMessage(const xrpcoutgoing* item) { return item->ErrorMessage; }
static inline xstrview xl6RpcOutgoingErrorData(const xrpcoutgoing* item) { return item->ErrorData; }
static inline int xl6RpcOutgoingWrite(const xrpcoutgoing* item, void* output, size_t capacity,
                                      const xrpcencodeconfig* config, size_t* written)
{
    return xrpcEncodeWrite(output, capacity, item, 1, false, config, written);
}

#endif
