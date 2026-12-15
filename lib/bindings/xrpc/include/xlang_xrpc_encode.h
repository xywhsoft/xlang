#ifndef XLANG_XRPC_ENCODE_H
#define XLANG_XRPC_ENCODE_H

#include "xlang_xrpc.h"

static inline int xl6RpcEncodeConfigInit(xrpcencodeconfig* config)
{
    return xrpcEncodeConfigInit(config);
}

static inline int xl6RpcEncodeOneSize(const xrpcoutgoing* item, bool batch,
                                      const xrpcencodeconfig* config, size_t* required)
{
    return xrpcEncodeSize(item, 1, batch, config, required);
}

static inline int xl6RpcEncodeOneWrite(void* output, size_t capacity, const xrpcoutgoing* item,
                                       bool batch, const xrpcencodeconfig* config, size_t* written)
{
    return xrpcEncodeWrite(output, capacity, item, 1, batch, config, written);
}

static inline int xl6RpcEncodeSize(const xrpcoutgoing* items, size_t count, bool batch,
                                   const xrpcencodeconfig* config, size_t* required)
{
    return xrpcEncodeSize(items, count, batch, config, required);
}

static inline int xl6RpcEncodeWrite(void* output, size_t capacity, const xrpcoutgoing* items,
                                    size_t count, bool batch, const xrpcencodeconfig* config, size_t* written)
{
    return xrpcEncodeWrite(output, capacity, items, count, batch, config, written);
}

/* Project only supplied fields. Omitted spans stay zero-initialized and
 * require neither empty language string values nor additional C calls. */
#define xl6RpcEncodeOneSizeFields1 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields2 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields3 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields4 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields5 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields6 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneSizeFields7 xl6RpcEncodeOneSize
#define xl6RpcEncodeOneWriteFields1 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields2 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields3 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields4 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields5 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields6 xl6RpcEncodeOneWrite
#define xl6RpcEncodeOneWriteFields7 xl6RpcEncodeOneWrite

/* The compiler checks overloads with standalone array groups separately.
 * Both names expand to the same typed function without a second call. */
#define xl6RpcEncodeSizeDefault xl6RpcEncodeSize
#define xl6RpcEncodeWriteDefault xl6RpcEncodeWrite

#endif
