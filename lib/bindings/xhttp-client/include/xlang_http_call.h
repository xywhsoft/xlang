#ifndef XLANG_HTTP_CALL_H
#define XLANG_HTTP_CALL_H

#include "xlang_http_client_api.h"

typedef struct XL6XhttpCallCompletion {
    const xhttpcallresult* Result;
    xhttpresponse* Response;
    xnetstream* Tcp;
    xtlsstream* Tls;
} XL6XhttpCallCompletion;

typedef struct XL6XhttpResponseSlot XL6XhttpResponseSlot;

typedef struct XL6XhttpCallHandlers {
    void (*Done)(xhttpcall*, XL6XhttpCallCompletion*, void*);
    bool (*Informational)(xhttpcall*, const xhttpresponse*, void*);
    bool (*Headers)(xhttpcall*, const xhttpresponse*, void*);
    bool (*Body)(xhttpcall*, const xhttpresponse*, const xbytesview*, void*);
    void* Data;
} XL6XhttpCallHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpCallPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpResponseSlotPolicy;

int xl6XhttpResponseSlotOpen(XL6XhttpResponseSlot**);
void xl6XhttpResponseSlotDrop(XL6XhttpResponseSlot*);
int xl6XhttpResponseSlotTake(XL6XhttpResponseSlot*, xhttpresponse**);
bool xl6XhttpCallTransferResponse(XL6XhttpCallCompletion*, XL6XhttpResponseSlot*);

int xl6XhttpClientSubmit(xhttpclient*, const xhttprequest*, const XL6XhttpCallOptions*, xvalue*, xvalue*,
    const XL6XhttpCallHandlers*, const XL6XhttpCallbackOwner*, xstrview, xbytesview, xbytesview, xhttpcall**);
#define xl6XhttpClientSubmitCancelable xl6XhttpClientSubmit
#define xl6XhttpClientSubmitViaProxy xl6XhttpClientSubmit
#define xl6XhttpClientSubmitConfigured xl6XhttpClientSubmit

int xl6XhttpClientGet(xhttpclient*, xstrview, const XL6XhttpCallOptions*, xvalue*, xvalue*,
    const XL6XhttpCallHandlers*, const XL6XhttpCallbackOwner*, xstrview, xbytesview, xbytesview, xhttpcall**);
int xl6XhttpClientPost(xhttpclient*, xstrview, xbytesview, xstrview, const XL6XhttpCallOptions*, xvalue*, xvalue*,
    const XL6XhttpCallHandlers*, const XL6XhttpCallbackOwner*, xstrview, xbytesview, xbytesview, xhttpcall**);
int xl6XhttpClientSendBytes(xhttpclient*, xstrview, xstrview, xbytesview, xstrview, const XL6XhttpCallOptions*, xvalue*, xvalue*,
    const XL6XhttpCallHandlers*, const XL6XhttpCallbackOwner*, xstrview, xbytesview, xbytesview, xhttpcall**);
#define xl6XhttpClientGetCancelable xl6XhttpClientGet
#define xl6XhttpClientGetViaProxy xl6XhttpClientGet
#define xl6XhttpClientGetConfigured xl6XhttpClientGet
#define xl6XhttpClientPostCancelable xl6XhttpClientPost
#define xl6XhttpClientPostViaProxy xl6XhttpClientPost
#define xl6XhttpClientPostConfigured xl6XhttpClientPost
#define xl6XhttpClientSendBytesCancelable xl6XhttpClientSendBytes
#define xl6XhttpClientSendBytesViaProxy xl6XhttpClientSendBytes
#define xl6XhttpClientSendBytesConfigured xl6XhttpClientSendBytes

static inline uint32 xl6XhttpCallState(const xhttpcall* call)
{
    return xrtHttpCallState(call);
}

static inline int xl6XhttpCallInfo(const xhttpcall* call, xhttpcallinfo* output)
{
    return xrtHttpCallInfo(call, output) ? 0 : -1;
}

static inline int xl6XhttpCallRetain(xhttpcall* call, xhttpcall** output)
{
    *output = xrtHttpCallRef(call);
    return *output ? 0 : -1;
}

static inline int xl6XhttpCallRequestClone(const xhttpcall* call, xhttprequest** output)
{
    *output = xrtHttpCallRequestClone(call);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpCallRaiseCause(const xhttpcall* call)
{
    const xerror* error = xrtHttpCallError(call);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline uint32 xl6XhttpCallWorkerIndex(const xhttpcall* call)
{
    return xrtNetWorkerIndex(xrtHttpCallWorker(call));
}

static inline int xl6XhttpCallCompletionResult(const XL6XhttpCallCompletion* completion)
{
    return completion->Result->Result;
}

static inline size_t xl6XhttpCallCompletionBuffered(const XL6XhttpCallCompletion* completion)
{
    return completion->Result->Buffered;
}

static inline bool xl6XhttpCallCompletionUpgraded(const XL6XhttpCallCompletion* completion)
{
    return completion->Result->Upgraded;
}

static inline void xl6XhttpCallCompletionInfo(const XL6XhttpCallCompletion* completion, xhttpcallinfo* output)
{
    *output = completion->Result->Info;
}

static inline const xerror* xl6XhttpCallCompletionError(const XL6XhttpCallCompletion* completion)
{
    return completion->Result->Error;
}

static inline uint16 xl6XhttpCallResponseStatus(const XL6XhttpCallCompletion* completion)
{
    return completion->Response ? xrtHttpResponseStatus(completion->Response) : 0;
}

static inline xbytesview xl6XhttpCallBodyBytes(const xbytesview* data)
{
    return *data;
}

#endif
