#ifndef XLANG_XWS_CLIENT_FUTURE_H
#define XLANG_XWS_CLIENT_FUTURE_H

#include "xlang_xws_client.h"

static inline xwsclientconfig xl6XwsClientOptions(const XL6XwsClientConfig* config, xstrview protocols)
{
    xwsclientconfig native = {.Connection = xl6XwsNativeConfig(&config->Connection, (xstrview){0}),
        .Protocols = protocols, .Deflate = config->Deflate, .EnableDeflate = config->EnableDeflate,
        .RequireDeflate = config->RequireDeflate};
    (void)xl6XhttpCallNativeOptions(&config->Http, (xstrview){0}, &native.Http);
    return native;
}

/* The generated key is already present in the returned request header. */
static inline int xl6XwsClientPrepare(xstrview url, const XL6XwsClientConfig* config, xstrview protocols,
    xhttprequest** output)
{
    char key[XWS_KEY_CAPACITY];
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsClientRequestCreate(url, &native, key);
    return *output ? 0 : -1;
}

static inline int xl6XwsClientPrepareRequest(const xhttprequest* request, const XL6XwsClientConfig* config,
    xstrview protocols, xhttprequest** output)
{
    char key[XWS_KEY_CAPACITY];
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsClientRequestClone(request, &native, key);
    return *output ? 0 : -1;
}

typedef bool (*XL6XwsHandshakeVisit)(const xwsclienthandshake*, void*);

static inline bool xl6XwsVisitHandshake(const xhttpresponse* response, xbytesview key,
    const XL6XwsClientConfig* config, xstrview protocols, XL6XwsHandshakeVisit visit, void* data)
{
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    xwsclienthandshake handshake;
    if (!xrtWsClientCheck(response, (xstrview){(const char*)key.Data, key.Size}, &native, &handshake)) return false;
    return visit(&handshake, data);
}

static inline xstrview xl6XwsNegotiatedProtocol(const xwsclienthandshake* value) { return value->Protocol; }
static inline bool xl6XwsNegotiatedProtocolMatches(const xwsclienthandshake* value, xstrview expected)
{
    return expected.Size && xrtStrEqual(value->Protocol, expected);
}
static inline bool xl6XwsNegotiatedCompression(const xwsclienthandshake* value) { return value->DeflateEnabled; }
static inline void xl6XwsNegotiatedDeflate(const xwsclienthandshake* value, xwsdeflate* output)
{
    *output = value->Deflate;
}

static inline int xl6XwsConnectAsync(xhttpclient* client, xstrview url, const XL6XwsClientConfig* config,
    xstrview protocols, xfuture** output)
{
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsConnectAsync(client, url, &native, NULL, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XwsConnectRequestAsync(xhttpclient* client, const xhttprequest* request,
    const XL6XwsClientConfig* config, xstrview protocols, xfuture** output)
{
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsConnectRequestAsync(client, request, &native, NULL, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XwsConnectSync(xhttpclient* client, xstrview url, const XL6XwsClientConfig* config,
    xstrview protocols, xwsclientresult** output)
{
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsConnectSync(client, url, &native, NULL, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XwsConnectRequestSync(xhttpclient* client, const xhttprequest* request,
    const XL6XwsClientConfig* config, xstrview protocols, xwsclientresult** output)
{
    xwsclientconfig native = xl6XwsClientOptions(config, protocols);
    *output = xrtWsConnectRequestSync(client, request, &native, NULL, NULL);
    return *output ? 0 : -1;
}

static inline void xl6XwsClientCancelUnpublished(xfuture* future)
{
    if (future) {
        (void)xrtFutureCancel(future);
        xrtFutureDestroy(future);
    }
}

static inline int xl6XwsConnectFutureResult(const xfuture* future, xwsclientresult** output)
{
    xfutureresult result;
    *output = NULL;
    if (!xrtFutureResult(future, &result)) {
        if (xrtErrorKind(xrtGetError()) != XERR_AGAIN) return -1;
        xrtClearError();
        return 0;
    }
    if (result.State != XFUTURE_RESOLVED) return 0;
    *output = xrtWsClientResultRef(result.Value);
    return *output ? 0 : -1;
}

static inline int xl6XwsClientResultRetain(xwsclientresult* result, xwsclientresult** output)
{
    *output = xrtWsClientResultRef(result);
    return *output ? 0 : -1;
}

typedef struct XL6XwsResultInfo {
    bool HasConnection;
    uint16 ResponseStatus;
} XL6XwsResultInfo;

extern const XL6_ForeignViewDescriptorV1 xl6XwsClientFuturePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XwsClientResultPolicy;
int xl6XwsClientResultRead(const xwsclientresult*, XL6XwsResultInfo*);
/* Future retains its value through the call. Copy only scalar observations. */
static inline int xl6XwsConnectFutureInfo(const xfuture* future, XL6XwsResultInfo* output)
{
    xfutureresult resolved;
    if (!xrtFutureResult(future, &resolved)) return -1;
    if (resolved.State != XFUTURE_RESOLVED || !resolved.Value) {
        xrtSetErrorKind(XERR_STATE);
        return -1;
    }
    return xl6XwsClientResultRead(resolved.Value, output);
}

int xl6XwsResultTakeConnection(xwsclientresult*, xwsconn**);
int xl6XwsResultTakeResponse(xwsclientresult*, xhttpresponse**);

#endif
