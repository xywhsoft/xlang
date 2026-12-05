#ifndef XLANG_XHTTP_SSE_CLIENT_H
#define XLANG_XHTTP_SSE_CLIENT_H

#include "xlang_http_client_api.h"
#include "xlang_xhttp_sse.h"

typedef struct XL6XhttpSseSession XL6XhttpSseSession;

typedef struct XL6XhttpSseConfig {
    xhttpsseparserconfig Parser;
    XL6XhttpCallOptions Http;
    size_t MaxReconnects;
    uint64 RetryMin;
    uint64 RetryMax;
} XL6XhttpSseConfig;

typedef struct XL6XhttpSseHandlers {
    bool (*Open)(xhttpsseclient*, const xhttpresponse*, void*);
    bool (*Message)(xhttpsseclient*, const xhttpssemessage*, void*);
    bool (*Comment)(xhttpsseclient*, const xstrview*, void*);
    bool (*Retry)(xhttpsseclient*, uint64, void*);
    void (*Retrying)(xhttpsseclient*, size_t, uint64, const xerror*, void*);
    void (*Close)(xhttpsseclient*, uint32, const xerror*, void*);
    void* Data;
} XL6XhttpSseHandlers;

typedef struct XL6XhttpSseCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XhttpSseCallbackOwner;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpSseSessionPolicy;

int xl6XhttpSseConnect(xhttpclient*, xstrview, const XL6XhttpSseConfig*, xvalue*, xvalue*,
    const XL6XhttpSseHandlers*, const XL6XhttpSseCallbackOwner*, xbytesview, xbytesview, XL6XhttpSseSession**);
int xl6XhttpSseConnectRequest(xhttpclient*, const xhttprequest*, const XL6XhttpSseConfig*, xvalue*, xvalue*,
    const XL6XhttpSseHandlers*, const XL6XhttpSseCallbackOwner*, xbytesview, xbytesview, XL6XhttpSseSession**);
#define xl6XhttpSseConnectCancelable xl6XhttpSseConnect
#define xl6XhttpSseConnectViaProxy xl6XhttpSseConnect
#define xl6XhttpSseConnectConfigured xl6XhttpSseConnect
#define xl6XhttpSseConnectRequestCancelable xl6XhttpSseConnectRequest
#define xl6XhttpSseConnectRequestViaProxy xl6XhttpSseConnectRequest
#define xl6XhttpSseConnectRequestConfigured xl6XhttpSseConnectRequest

void xl6XhttpSseDrop(XL6XhttpSseSession*);
int xl6XhttpSseRetain(XL6XhttpSseSession*, XL6XhttpSseSession**);
bool xl6XhttpSseStop(XL6XhttpSseSession*);
bool xl6XhttpSseResume(XL6XhttpSseSession*);
uint32 xl6XhttpSseState(const XL6XhttpSseSession*);
bool xl6XhttpSsePaused(const XL6XhttpSseSession*);
int xl6XhttpSseInfo(const XL6XhttpSseSession*, xhttpsseclientinfo*);
bool xl6XhttpSseRaiseCause(const XL6XhttpSseSession*);

static inline void xl6XhttpSseDefaults(XL6XhttpSseConfig* output)
{
    xhttpsseclientconfig config;
    xrtHttpSseClientConfigInit(&config);
    *output = (XL6XhttpSseConfig){config.Parser, xl6XhttpCallOptions(&config.Http),
        config.MaxReconnects, config.RetryMin, config.RetryMax};
}

static inline bool xl6XhttpSseCallbackRaiseCause(const xerror* error)
{
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline uint32 xl6XhttpSseErrorKind(const xerror* error)
{
    return xrtErrorKind(error);
}

static inline xbytesview xl6XhttpSseErrorDomain(const xerror* error)
{
    return xl6XhttpSseBytes(xrtErrorDomainView(error));
}

static inline xbytesview xl6XhttpSseErrorMessage(const xerror* error)
{
    return xl6XhttpSseBytes(xrtErrorMessageView(error));
}

static inline xbytesview xl6XhttpSseMessageType(const xhttpssemessage* message)
{
    return xl6XhttpSseBytes(message->Type);
}

static inline xbytesview xl6XhttpSseMessageData(const xhttpssemessage* message)
{
    return xl6XhttpSseBytes(message->Data);
}

static inline xbytesview xl6XhttpSseMessageLastEventId(const xhttpssemessage* message)
{
    xstrview id = message->LastEventId;
    return xl6XhttpSseBytes(id.Data ? id : (xstrview){"", 0});
}

static inline xbytesview xl6XhttpSseCommentText(const xstrview* comment)
{
    return xl6XhttpSseBytes(*comment);
}

static inline uint32 xl6XhttpSseControlState(const xhttpsseclient* session)
{
    return xrtHttpSseClientState(session);
}

static inline int xl6XhttpSseControlInfo(const xhttpsseclient* session, xhttpsseclientinfo* output)
{
    return xrtHttpSseClientInfo(session, output) ? 0 : -1;
}

#endif
