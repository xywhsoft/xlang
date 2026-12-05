#ifndef XLANG_HTTP_CLIENT_API_H
#define XLANG_HTTP_CLIENT_API_H

#include "xlang_xhttp_client.h"
#include "xlang_xhttp_exchange.h"

typedef struct XL6XhttpClientConfig {
    xhttp1callconfig Stream;
    xhttp1exchangeconfig Exchange;
    int64 Timeout;
    int64 IdleTimeout;
    xhttpredirectconfig Redirect;
    xhttpclientpoolconfig Pool;
} XL6XhttpClientConfig;

typedef struct XL6XhttpCallOptions {
    xhttp1targetform TargetForm;
    int64 Timeout;
    int64 IdleTimeout;
    uint64 ResponseBodyLimit;
    xhttpredirectmode Redirect;
} XL6XhttpCallOptions;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientResultPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientFuturePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientShutdownPolicy;

int xl6XhttpClientOpen(xvalue* engine, const XL6XhttpClientConfig* config, xhttpclient** output);

static inline void xl6XhttpClientConfigInit(XL6XhttpClientConfig* output)
{
    xhttpclientconfig config;
    xrtHttpClientConfigInit(&config);
    *output = (XL6XhttpClientConfig){config.Call, config.Exchange, config.Timeout,
        config.IdleTimeout, config.Redirect, config.Pool};
}

static inline void xl6XhttpCallOptionsInit(XL6XhttpCallOptions* output)
{
    xhttpcalloptions options;
    xrtHttpCallOptionsInit(&options);
    *output = (XL6XhttpCallOptions){options.Request.TargetForm, options.Timeout,
        options.IdleTimeout, options.ResponseBodyLimit, options.Redirect};
}

static inline const xhttpcalloptions* xl6XhttpCallNativeOptions(const XL6XhttpCallOptions* options,
    xstrview target, xhttpcalloptions* native)
{
    if (!options) return NULL;
    xrtHttpCallOptionsInit(native);
    native->Request.TargetForm = options->TargetForm;
    native->Request.CustomTarget = target;
    native->Timeout = options->Timeout;
    native->IdleTimeout = options->IdleTimeout;
    native->ResponseBodyLimit = options->ResponseBodyLimit;
    native->Redirect = options->Redirect;
    return native;
}

static inline int xl6XhttpClientRetain(xhttpclient* client, xhttpclient** output)
{
    *output = xrtHttpClientRef(client);
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientStats(const xhttpclient* client, xhttpclientstats* output)
{
    return xrtHttpClientStats(client, output);
}

static inline int xl6XhttpClientWaitAsync(xhttpclient* client, xfuture** output)
{
    *output = xrtHttpClientWaitAsync(client);
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientDoDefaultAsync(xhttpclient* client, const xhttprequest* request, xfuture** output)
{
    *output = xrtHttpClientDoAsync(client, request, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientDoDefaultSync(xhttpclient* client, const xhttprequest* request, xhttpresult** output)
{
    *output = xrtHttpClientDoSync(client, request, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientDoAsync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xstrview customTarget, xfuture** output)
{
    xhttpcalloptions native;
    *output = xrtHttpClientDoAsync(client, request, xl6XhttpCallNativeOptions(options, customTarget, &native));
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientDoSync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xstrview customTarget, xhttpresult** output)
{
    xhttpcalloptions native;
    *output = xrtHttpClientDoSync(client, request, xl6XhttpCallNativeOptions(options, customTarget, &native));
    return *output ? 0 : -1;
}

#define XL6_XHTTP_EASY(Name, Suffix, Type) \
static inline int xl6XhttpClient##Name##Suffix(xhttpclient* client, xstrview url, \
    const XL6XhttpCallOptions* options, Type** output) \
{ \
    xhttpcalloptions native; \
    *output = xrtHttpClient##Name##Suffix(client, url, xl6XhttpCallNativeOptions(options, (xstrview){0}, &native)); \
    return *output ? 0 : -1; \
}
XL6_XHTTP_EASY(Get, Async, xfuture)
XL6_XHTTP_EASY(Get, Sync, xhttpresult)
#undef XL6_XHTTP_EASY

#define XL6_XHTTP_EASY_BODY(Suffix, Type) \
static inline int xl6XhttpClientPost##Suffix(xhttpclient* client, xstrview url, xbytesview body, \
    xstrview contentType, const XL6XhttpCallOptions* options, Type** output) \
{ \
    xhttpcalloptions native; \
    *output = xrtHttpClientPost##Suffix(client, url, body, contentType, \
        xl6XhttpCallNativeOptions(options, (xstrview){0}, &native)); \
    return *output ? 0 : -1; \
} \
static inline int xl6XhttpClientSendBytes##Suffix(xhttpclient* client, xstrview method, xstrview url, \
    xbytesview body, xstrview contentType, const XL6XhttpCallOptions* options, Type** output) \
{ \
    xhttpcalloptions native; \
    *output = xrtHttpClientSendBytes##Suffix(client, method, url, body, contentType, \
        xl6XhttpCallNativeOptions(options, (xstrview){0}, &native)); \
    return *output ? 0 : -1; \
}
XL6_XHTTP_EASY_BODY(Async, xfuture)
XL6_XHTTP_EASY_BODY(Sync, xhttpresult)
#undef XL6_XHTTP_EASY_BODY

static inline int xl6XhttpClientFutureResult(const xfuture* future, xhttpresult** output)
{
    xfutureresult result;
    *output = NULL;
    if (!xrtFutureResult(future, &result)) {
        if (xrtErrorKind(xrtGetError()) != XERR_AGAIN) return -1;
        xrtClearError();
        return 0;
    }
    if (result.State != XFUTURE_RESOLVED) return 0;
    *output = xrtHttpResultRef(result.Value);
    return *output ? 0 : -1;
}

static inline bool xl6XhttpClientRaiseFutureError(const xfuture* future)
{
    const xerror* error = xrtFutureError(future);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

#define XL6_XHTTP_COMPLETION(Name) \
static inline void xl6Xhttp##Name##Drop(xfuture* future) { xrtFutureDestroy(future); } \
static inline int xl6Xhttp##Name##State(const xfuture* future) { return xrtFutureState(future); } \
static inline int xl6Xhttp##Name##Wait(xfuture* future, int64 timeout) { return xrtFutureWaitFor(future, timeout); } \
static inline bool xl6Xhttp##Name##Cancel(xfuture* future) { return xrtFutureCancel(future); } \
static inline bool xl6Xhttp##Name##RaiseCause(const xfuture* future) { return xl6XhttpClientRaiseFutureError(future); }
XL6_XHTTP_COMPLETION(Future)
XL6_XHTTP_COMPLETION(Shutdown)
#undef XL6_XHTTP_COMPLETION

static inline int xl6XhttpClientResultRetain(xhttpresult* result, xhttpresult** output)
{
    *output = xrtHttpResultRef(result);
    return *output ? 0 : -1;
}

static inline int xl6XhttpClientTakeResponse(xhttpresult* result, xhttpresponse** output)
{
    *output = xrtHttpResultTakeResponse(result);
    return 0;
}

static inline int xl6XhttpClientResultInfo(const xhttpresult* result, xhttpcallinfo* output)
{
    return xrtHttpResultInfo(result, output);
}

#endif
