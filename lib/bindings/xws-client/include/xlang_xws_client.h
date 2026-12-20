#ifndef XLANG_XWS_CLIENT_H
#define XLANG_XWS_CLIENT_H

#include "xlang_xws_client_runtime.h"
#include "xlang_xws_connection.h"
#include "xlang_http_call.h"
#include "xlang_http_upgrade.h"

typedef struct XL6XwsClientConfig {
    XL6XwsConnectionConfig Connection;
    XL6XhttpCallOptions Http;
    xwsdeflate Deflate;
    bool EnableDeflate, RequireDeflate;
} XL6XwsClientConfig;

typedef struct XL6XwsClientCompletion {
    xnetresult Result;
    uint16 ResponseStatus;
    const xerror* Error;
} XL6XwsClientCompletion;

typedef struct XL6XwsConnectAttempt XL6XwsConnectAttempt;

typedef void (*XL6XwsClientDone)(xhttpcall*, XL6XwsClientCompletion*, void*);

typedef struct XL6XwsClientHandlers {
    void (*MessageBegin)(xwsconn*, const xwsmessageinfo*, void*);
    void (*MessageData)(xwsconn*, const xbytesview*, void*);
    void (*MessageEnd)(xwsconn*, void*);
    void (*Close)(xwsconn*, const xwsconnclose*, const xerror*, void*);
    void* Data;
} XL6XwsClientHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6XwsConnectAttemptPolicy;
void xl6XwsConnectDrop(XL6XwsConnectAttempt*);
bool xl6XwsConnectCancel(XL6XwsConnectAttempt*);
int xl6XwsConnectWait(XL6XwsConnectAttempt*, int64);
int xl6XwsConnectResult(const XL6XwsConnectAttempt*, int*);
bool xl6XwsConnectRaiseCause(const XL6XwsConnectAttempt*);
int xl6XwsConnectTake(XL6XwsConnectAttempt*, xwsconn**);
int xl6XwsConnectTakeResponse(XL6XwsConnectAttempt*, xhttpresponse**);
#define xl6XwsClientResponseDrop xrtHttpResponseDestroy
#define xl6XwsClientRequestDrop xrtHttpRequestDestroy

int xl6XwsClientAttachTcp(XL6XhttpUpgradeSlot*, const XL6XwsConnectionConfig*, xstrview,
    const XL6XwsClientHandlers*, const XL6XhttpCallbackOwner*, xwsconn**);
int xl6XwsClientAttachTls(XL6XhttpUpgradeSlot*, const XL6XwsConnectionConfig*, xstrview,
    const XL6XwsClientHandlers*, const XL6XhttpCallbackOwner*, xwsconn**);
int xl6XwsClientConnect(xhttpclient*, xstrview, const XL6XwsClientConfig*, xstrview, XL6XwsClientDone,
    void*, const XL6XhttpCallbackOwner*, const XL6XwsClientHandlers*, const XL6XhttpCallbackOwner*,
    XL6XwsConnectAttempt**);
int xl6XwsClientConnectRequest(xhttpclient*, const xhttprequest*, const XL6XwsClientConfig*, xstrview,
    XL6XwsClientDone, void*, const XL6XhttpCallbackOwner*, const XL6XwsClientHandlers*,
    const XL6XhttpCallbackOwner*, XL6XwsConnectAttempt**);

static inline void xl6XwsClientConfigInit(XL6XwsClientConfig* output)
{
    xwsclientconfig native;
    xrtWsClientConfigInit(&native);
    *output = (XL6XwsClientConfig){xl6XwsConnectionOptions(&native.Connection), xl6XhttpCallOptions(&native.Http),
        native.Deflate, native.EnableDeflate, native.RequireDeflate};
}

static inline int xl6XwsClientRequest(xstrview url, xhttprequest** output)
{
    *output = xrtWsRequestCreate(url);
    return *output ? 0 : -1;
}

static inline int xl6XwsClientResult(const XL6XwsClientCompletion* result) { return result->Result; }
static inline uint16 xl6XwsClientStatus(const XL6XwsClientCompletion* result) { return result->ResponseStatus; }

static inline const xerror* xl6XwsClientError(const XL6XwsClientCompletion* result) { return result->Error; }

#endif
