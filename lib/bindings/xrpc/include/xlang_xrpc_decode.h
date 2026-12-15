#ifndef XLANG_XRPC_DECODE_H
#define XLANG_XRPC_DECODE_H

#include "xlang_xrpc_pending.h"

typedef struct XL6RpcDecoder XL6RpcDecoder;
extern const XL6_ForeignViewDescriptorV1 xl6RpcDecoderPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcResponsesPolicy;

/* Never return an address borrowed from a language argument. All offsets
 * count bytes from the beginning of the complete, unmodified document. */
typedef struct XL6RpcTextRange {
    size_t Offset, Size;
} XL6RpcTextRange;

typedef struct XL6RpcValue {
    unsigned int Kind;
    XL6RpcTextRange Raw;
} XL6RpcValue;

typedef struct XL6RpcMessage {
    unsigned int Kind, Reason;
    uint32 Flags;
    XL6RpcTextRange Wire;
    XL6RpcValue Id, Method, Params, Result, Error;
    XL6RpcValue ErrorCode, ErrorMessage, ErrorData;
} XL6RpcMessage;

typedef struct XL6RpcResponseInfo {
    size_t Size, Count, OwnedBytes;
    bool Batch;
} XL6RpcResponseInfo;

XL6RpcMessage xl6RpcProjectMessage(xstrview, const xrpcmessage*);
int xl6RpcDecoderAllocate(size_t, XL6RpcDecoder**);
void xl6RpcDecoderFree(XL6RpcDecoder*);
int xl6RpcDecode(XL6RpcDecoder*, xstrview, const xrpcdecodeconfig*, int*, xrpcdocument*);
int xl6RpcDecoderGet(XL6RpcDecoder*, size_t, XL6RpcMessage*);
int xl6RpcText(xstrview, XL6RpcTextRange, xstrview*);
int xl6RpcResponsesRead(XL6RpcDecoder*, xstrview, const xrpcresponseconfig*, int*);
int xl6RpcReceive(xrpcpending*, xstrview, XL6RpcDecoder*, XL6RpcResolutions*, const xrpcresponseconfig*, int*);
bool xl6RpcDecoderRaiseDiagnostic(XL6RpcDecoder*);
int xl6RpcDecoderSnapshot(XL6RpcDecoder*, xrpcresponses**);
int xl6RpcReceiveInfo(XL6RpcDecoder*, xrpcreceiveinfo*);
int xl6RpcResponsesRetain(xrpcresponses*, xrpcresponses**);
int xl6RpcResponsesInfo(xrpcresponses*, XL6RpcResponseInfo*);
int xl6RpcResponsesGet(xrpcresponses*, size_t, XL6RpcMessage*);
int xl6RpcResponsesWire(xrpcresponses*, xstrview*);
int xl6RpcResponsesId(xrpcresponses*, size_t, xstrview*);
int xl6RpcResponsesText(xrpcresponses*, XL6RpcTextRange, xstrview*);

static inline int xl6RpcDecodeConfigInit(xrpcdecodeconfig* config)
{
    return xrpcDecodeConfigInit(config);
}

static inline int xl6RpcResponseConfigInit(xrpcresponseconfig* config)
{
    return xrpcResponseConfigInit(config);
}

#endif
