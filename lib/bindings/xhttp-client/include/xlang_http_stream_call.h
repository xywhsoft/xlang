#ifndef XLANG_HTTP_STREAM_CALL_H
#define XLANG_HTTP_STREAM_CALL_H

#include "xlang_http_upgrade.h"

typedef struct XL6XhttpStreamEnd {
    XL6XhttpCallCompletion Handles;
    const xhttp1callresult* Result;
} XL6XhttpStreamEnd;

typedef struct XL6XhttpStreamHandlers {
    void (*Done)(xhttp1call*, XL6XhttpStreamEnd*, void*);
    void (*Progress)(xhttp1call*, uint32, size_t, void*);
    void* Data;
} XL6XhttpStreamHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpStreamCallPolicy;

int xl6XhttpStreamCallTcp(XL6XhttpUpgradeSlot*, const xhttprequest*, const xhttp1callconfig*,
    const xhttp1exchangeconfig*, const XL6XhttpStreamHandlers*, const XL6XhttpCallbackOwner*, xhttp1call**);
int xl6XhttpStreamCallTls(XL6XhttpUpgradeSlot*, const xhttprequest*, const xhttp1callconfig*,
    const xhttp1exchangeconfig*, const XL6XhttpStreamHandlers*, const XL6XhttpCallbackOwner*, xhttp1call**);
void xl6XhttpRollbackStreamCall(xhttp1call* call);

static inline int xl6XhttpStreamCallRetain(xhttp1call* call, xhttp1call** output)
{
    *output = xrtHttp1CallRef(call);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpStreamCallRaise(const xhttp1call* call)
{
    const xerror* error = xrtHttp1CallError(call);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline int xl6XhttpStreamResult(const XL6XhttpStreamEnd* end)
{
    return end->Result->Result;
}

static inline size_t xl6XhttpStreamBuffered(const XL6XhttpStreamEnd* end)
{
    return end->Result->Buffered;
}

static inline bool xl6XhttpStreamReusable(const XL6XhttpStreamEnd* end)
{
    return end->Result->Reusable;
}

static inline bool xl6XhttpStreamUpgraded(const XL6XhttpStreamEnd* end)
{
    return end->Result->Upgraded;
}

static inline uint16 xl6XhttpStreamStatus(const XL6XhttpStreamEnd* end)
{
    return xl6XhttpCallResponseStatus(&end->Handles);
}

static inline const xerror* xl6XhttpStreamError(const XL6XhttpStreamEnd* end)
{
    return end->Result->Error;
}

static inline bool xl6XhttpStreamTransferResponse(XL6XhttpStreamEnd* end, XL6XhttpResponseSlot* slot)
{
    return xl6XhttpCallTransferResponse(&end->Handles, slot);
}

static inline bool xl6XhttpStreamTransferTcp(XL6XhttpStreamEnd* end, XL6XhttpUpgradeSlot* slot)
{
    return xl6XhttpCallTransferTcp(&end->Handles, slot);
}

static inline bool xl6XhttpStreamTransferTls(XL6XhttpStreamEnd* end, XL6XhttpUpgradeSlot* slot)
{
    return xl6XhttpCallTransferTls(&end->Handles, slot);
}

#endif
