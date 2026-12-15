#ifndef XLANG_XRPC_CALL_H
#define XLANG_XRPC_CALL_H

#include "xlang_xrpc_decode.h"

typedef struct XL6RpcCallFuture XL6RpcCallFuture;
typedef struct XL6RpcWakeSignal XL6RpcWakeSignal;
extern const XL6_ForeignViewDescriptorV1 xl6RpcCallPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcCallFuturePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcWakeSignalPolicy;

/* Wake, Drop and User form one native, non-reentrant signal binding. */
typedef struct XL6RpcCallConfig {
    size_t Size;
    int64 Timeout;
} XL6RpcCallConfig;

typedef struct XL6RpcCallResult {
    unsigned int Status, Delivery;
    size_t Index, Count;
    bool HasResponses, HasCause;
} XL6RpcCallResult;

int xl6RpcCallFutureAllocate(XL6RpcCallFuture**);
void xl6RpcCallFutureDrop(XL6RpcCallFuture*);
int xl6RpcWakeSignalAllocate(XL6RpcWakeSignal**);
void xl6RpcWakeSignalDrop(XL6RpcWakeSignal*);
bool xl6RpcWakeSignalRetain(XL6RpcWakeSignal*);
bool xl6RpcWakeSignalReset(XL6RpcWakeSignal*);
void xl6RpcWakeSignalSet(void*);
bool xl6RpcCallFutureReserve(XL6RpcCallFuture*);
void xl6RpcCallFuturePublish(XL6RpcCallFuture*, bool, xfuture*);
void xl6RpcCallFutureRollback(XL6RpcCallFuture*);
int xl6RpcWakeSignalWaitFor(XL6RpcWakeSignal*, int64);
int xl6RpcCallCreate(const XL6RpcCallConfig*, XL6RpcCallFuture*, XL6RpcWakeSignal*, xrpccall**);
int xl6RpcBatchCallCreate(const XL6RpcCallConfig*, size_t, XL6RpcCallFuture*, XL6RpcWakeSignal*, xrpccall**);
int xl6RpcCallFutureState(XL6RpcCallFuture*);
int xl6RpcCallFutureDone(XL6RpcCallFuture*, bool*);
int xl6RpcCallFutureCancel(XL6RpcCallFuture*, bool*);
int xl6RpcCallFutureWaitFor(XL6RpcCallFuture*, int64);
int xl6RpcCallFutureResult(XL6RpcCallFuture*, XL6RpcCallResult*);
int xl6RpcCallFutureIndex(XL6RpcCallFuture*, size_t, size_t*);
int xl6RpcCallFutureResponses(XL6RpcCallFuture*, xrpcresponses**);
bool xl6RpcCallFutureRaiseCause(XL6RpcCallFuture*);

static inline int xl6RpcCallConfigInit(XL6RpcCallConfig* output)
{
    xrpccallconfig config;
    if (!xrpcCallConfigInit(&config)) return 0;
    *output = (XL6RpcCallConfig){config.Size, config.Timeout};
    return 1;
}

static inline void xl6RpcCallDrop(xrpccall* call) { (void)xrpcCallDestroy(call); }
static inline size_t xl6RpcNoIndex(void) { return SIZE_MAX; }
static inline int xl6RpcCallPoll(xrpccall* call) { return xrpcCallPoll(call); }
static inline int xl6RpcCallFinish(xrpccall* call, unsigned int status,
    xrpcresponses* responses, size_t index, const xerror* cause)
{
    return xrpcCallFinish(call, (xrpccallstatus)status, responses, index, cause);
}

static inline int xl6RpcBatchCallFinish(xrpccall* call, xrpcresponses* responses,
    const size_t* indices, size_t count, const xerror* cause)
{
    return xrpcBatchCallFinish(call, responses, indices, count, cause);
}

static inline int xl6RpcCallFinishError(xrpccall* call, unsigned int status,
    xrpcresponses* responses, size_t index, xerror* cause)
{
    return xrpcCallFinish(call, (xrpccallstatus)status, responses, index, cause);
}

static inline int xl6RpcBatchCallFinishError(xrpccall* call, xrpcresponses* responses,
    const size_t* indices, size_t count, xerror* cause)
{
    return xrpcBatchCallFinish(call, responses, indices, count, cause);
}

#endif
