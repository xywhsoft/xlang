#ifndef XLANG_HTTP_COMPRESS_H
#define XLANG_HTTP_COMPRESS_H

#include "xlang_xhttp_server_runtime.h"

/* Reserve one byte for the independent negotiation result. A successful
 * factory can return NULL for both SKIP and NOT_ACCEPTABLE. */
static inline bool xl6HttpHasResultByte(const void* data, size_t size)
{
    if (data && size) return true;
    xrtSetErrorKind(XERR_ARGUMENT);
    return false;
}

static inline int xl6HttpCompressionStatus(const void* data, size_t size)
{
    return xl6HttpHasResultByte(data, size) ? *(const unsigned char*)data : XHTTP_REPLY_COMPRESS_ERROR;
}

typedef void (*XL6CompressionResult)(int, void*);

static inline int xl6HttpNotifyReply(const xhttpacceptencoding* accept, xstrview method,
    const xhttpreply* input, const xhttpreplycompressconfig* config,
    XL6CompressionResult report, void* data, xhttpreply** output)
{
    xhttpreplycompressstatus result = xrtHttpReplyCompress(accept, method, input, config, output);
    if (result == XHTTP_REPLY_COMPRESS_ERROR) return -1;
    report((int)result, data);
    return 0;
}

static inline int xl6HttpNotifyRequestReply(const xhttpserverrequest* request, const xhttpreply* input,
    const xhttpreplycompressconfig* config, XL6CompressionResult report, void* data, xhttpreply** output)
{
    xhttpreplycompressstatus result = xrtHttpServerReplyCompress(request, input, config, output);
    if (result == XHTTP_REPLY_COMPRESS_ERROR) return -1;
    report((int)result, data);
    return 0;
}

#define xl6HttpNotifyOwnedRequestReply xl6HttpNotifyRequestReply

static inline void xl6HttpStoreResult(int result, void* data)
{
    *(unsigned char*)data = (unsigned char)result;
}

static inline int xl6HttpEncodeReply(const xhttpacceptencoding* accept, xstrview method,
    const xhttpreply* input, const xhttpreplycompressconfig* config,
    void* data, size_t size, xhttpreply** output)
{
    if (!xl6HttpHasResultByte(data, size)) return -1;
    return xl6HttpNotifyReply(accept, method, input, config, xl6HttpStoreResult, data, output);
}

static inline int xl6HttpEncodeRequestReply(const xhttpserverrequest* request, const xhttpreply* input,
    const xhttpreplycompressconfig* config, void* data, size_t size, xhttpreply** output)
{
    if (!xl6HttpHasResultByte(data, size)) return -1;
    return xl6HttpNotifyRequestReply(request, input, config, xl6HttpStoreResult, data, output);
}

#define xl6HttpEncodeOwnedRequestReply xl6HttpEncodeRequestReply

#endif
