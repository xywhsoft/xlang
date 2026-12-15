#ifndef XLANG_XRPC_DUPLEX_H
#define XLANG_XRPC_DUPLEX_H

#include "xlang_xrpc_call.h"

#include <string.h>

/* Only the three trailing callback/context fields are supplied by the
 * binding. All configurable limits retain their native offsets and widths. */
typedef struct XL6RpcDuplexConfig {
    size_t Size;
    xrpcencodeconfig Encode;
    xrpcresponseconfig Response;
    size_t MaxOperations;
    size_t MaxPendingCalls;
    size_t MaxIncoming;
    size_t MaxControlBytes;
    size_t MaxFixedBytes;
    size_t MaxOutputs;
    size_t MaxOutputBytes;
    size_t MaxResults;
    size_t MaxResultBytes;
    size_t MaxTemporaryBytes;
    size_t MaxWork;
} XL6RpcDuplexConfig;

#define RPC_CONFIG_FIELD(name) \
    _Static_assert(offsetof(XL6RpcDuplexConfig, name) == offsetof(xrpcduplexconfig, name), "RPC config offset"); \
    _Static_assert(__builtin_types_compatible_p(__typeof__(((XL6RpcDuplexConfig*)0)->name), \
                                               __typeof__(((xrpcduplexconfig*)0)->name)), "RPC config type")
RPC_CONFIG_FIELD(Size);
RPC_CONFIG_FIELD(Encode);
RPC_CONFIG_FIELD(Response);
RPC_CONFIG_FIELD(MaxOperations);
RPC_CONFIG_FIELD(MaxPendingCalls);
RPC_CONFIG_FIELD(MaxIncoming);
RPC_CONFIG_FIELD(MaxControlBytes);
RPC_CONFIG_FIELD(MaxFixedBytes);
RPC_CONFIG_FIELD(MaxOutputs);
RPC_CONFIG_FIELD(MaxOutputBytes);
RPC_CONFIG_FIELD(MaxResults);
RPC_CONFIG_FIELD(MaxResultBytes);
RPC_CONFIG_FIELD(MaxTemporaryBytes);
RPC_CONFIG_FIELD(MaxWork);
#undef RPC_CONFIG_FIELD
_Static_assert(sizeof(XL6RpcDuplexConfig) == offsetof(xrpcduplexconfig, Wake), "RPC config prefix");

typedef struct XL6RpcDuplex XL6RpcDuplex;
typedef struct XL6RpcSender XL6RpcSender;
typedef struct XL6RpcJob {
    uint64 Token;
    xstrview Input;
    xbytesview Context;
    const xrpcdocument* Document;
    const xrpcmessage* Messages;
} XL6RpcJob;
typedef struct XL6RpcJobOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6RpcJobOwner;
typedef bool (*XL6RpcJobHandler)(const XL6RpcJob*, void*);

extern const XL6_ForeignViewDescriptorV1 xl6RpcDuplexPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcSenderPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6RpcOutputPolicy;

int xl6RpcDuplexCreate(const XL6RpcDuplexConfig*, XL6RpcWakeSignal*, XL6RpcDuplex**);
int xl6RpcDuplexHost(const XL6RpcDuplexConfig*, XL6RpcJobHandler, void*, const XL6RpcJobOwner*,
                     XL6RpcWakeSignal*, XL6RpcDuplex**);
void xl6RpcDuplexDrop(XL6RpcDuplex*);
bool xl6RpcDuplexTryDestroy(XL6RpcDuplex*);

/* Only consumers of dispose() need foreign view runtime calls. Keep them
 * out of the standalone ID-only and C-host adapter objects. */
static inline bool xl6RpcDuplexDestroy(XL6_ForeignView* view)
{
    XL6_ForeignViewCallV1 call = {0};
    if (!xl6ForeignViewCallBeginV1(view, &call, NULL, 0)) return false;
    XL6RpcDuplex* endpoint = call.raw;
    bool consumed = xl6RpcDuplexTryDestroy(endpoint);
    bool ended = xl6ForeignViewCallEndV1(&call);
    if (!consumed) return false;
    return xl6ForeignViewCloseV1(view) && ended;
}
int xl6RpcDuplexSender(XL6RpcDuplex*, XL6RpcSender**);
void xl6RpcSenderDrop(XL6RpcSender*);
int xl6RpcDuplexCall(XL6RpcDuplex*, xstrview, xstrview, int64, XL6RpcCallFuture*);
int xl6RpcDuplexNotify(XL6RpcDuplex*, xstrview, xstrview, int64, XL6RpcCallFuture*);
int xl6RpcDuplexBatch(XL6RpcDuplex*, const xrpcduplexitem*, size_t, int64, XL6RpcCallFuture*);
int xl6RpcSenderCall(XL6RpcSender*, xstrview, xstrview, int64, XL6RpcCallFuture*);
int xl6RpcSenderNotify(XL6RpcSender*, xstrview, xstrview, int64, XL6RpcCallFuture*);
int xl6RpcSenderBatch(XL6RpcSender*, const xrpcduplexitem*, size_t, int64, XL6RpcCallFuture*);
bool xl6RpcSenderClose(XL6RpcSender*, unsigned int);
bool xl6RpcDuplexClose(XL6RpcDuplex*, unsigned int);
bool xl6RpcDuplexStep(XL6RpcDuplex*);
int xl6RpcDuplexNext(XL6RpcDuplex*, xrpcduplexoutput**);
uint64 xl6RpcDuplexToken(XL6RpcDuplex*);
bool xl6RpcDuplexStarted(XL6RpcDuplex*, uint64);
bool xl6RpcDuplexSent(XL6RpcDuplex*, uint64);
int xl6RpcDuplexReceive(XL6RpcDuplex*, xstrview, xbytesview);
bool xl6RpcDuplexRaiseDiagnostic(XL6RpcDuplex*);
int xl6RpcDuplexReply(XL6RpcDuplex*, uint64, xstrview);
int xl6RpcDuplexInfo(XL6RpcDuplex*, xrpcduplexinfo*);

static inline int xl6RpcDuplexConfigInit(XL6RpcDuplexConfig* output)
{
    xrpcduplexconfig config;
    if (!xrpcDuplexConfigInit(&config)) return 0;
    memcpy(output, &config, sizeof(*output));
    return 1;
}

static inline int xl6RpcDuplexReceiveText(XL6RpcDuplex* endpoint, xstrview input)
{
    return xl6RpcDuplexReceive(endpoint, input, (xbytesview){0});
}

static inline int xl6RpcDuplexOutputRetain(xrpcduplexoutput* wire, xrpcduplexoutput** output)
{
    *output = NULL;
    if (!xrpcDuplexOutputRetain(wire)) return -1;
    *output = wire;
    return 0;
}

static inline xstrview xl6RpcJobInput(const XL6RpcJob* job) { return job->Input; }
static inline xbytesview xl6RpcJobContext(const XL6RpcJob* job) { return job->Context; }
static inline bool xl6RpcJobValid(const XL6RpcJob* job) { return job->Document != NULL; }

static inline int xl6RpcJobDocument(const XL6RpcJob* job, xrpcdocument* output)
{
    if (!job->Document) {
        xrtSetErrorKind(XERR_STATE);
        return 0;
    }
    *output = *job->Document;
    return 1;
}

static inline int xl6RpcJobGet(const XL6RpcJob* job, size_t index, XL6RpcMessage* output)
{
    if (!job->Document || index >= job->Document->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return 0;
    }
    *output = xl6RpcProjectMessage(job->Input, job->Messages + index);
    return 1;
}

#endif
