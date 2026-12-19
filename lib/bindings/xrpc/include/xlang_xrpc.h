#ifndef XLANG_XRPC_H
#define XLANG_XRPC_H

#include <xrt.h>
#define XRPC_MODULE_XRPC_RECEIVE
#define XRPC_MODULE_XRPC_DISPATCH
#define XRPC_MODULE_XRPC_METHODS
#define XRPC_MODULE_XRPC_DUPLEX
#include "../vendor/xrpc.h"

/* @c_output consumes int status. Only widen the native bool. */
static inline int xl6RpcIdConfigInit(xrpcidconfig* config)
{
    return xrpcIdConfigInit(config);
}

static inline int xl6RpcIdKeySize(xstrview input, const xrpcidconfig* config, size_t* required)
{
    return xrpcIdKeySize(input, config, required);
}

static inline int xl6RpcIdKeyWrite(void* output, size_t capacity, xstrview input,
                                  const xrpcidconfig* config, size_t* written)
{
    return xrpcIdKeyWrite(output, capacity, input, config, written);
}

#endif
