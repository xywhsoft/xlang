#ifndef XLANG_HTTP_CLIENT_API_H
#define XLANG_HTTP_CLIENT_API_H

#include "xlang_xhttp_client.h"
#include "xlang_xhttp_exchange.h"

typedef struct XL6XhttpCacheSettings {
    uint64 MaxBody;
    uint64 HeuristicMax;
    size_t MaxRanges;
    uint32 HeuristicPercent;
    bool Shared;
    bool Heuristic;
    bool Strict;
} XL6XhttpCacheSettings;

typedef struct XL6XhttpClientConfig {
    xhttp1callconfig Stream;
    xhttp1exchangeconfig Exchange;
    int64 Timeout;
    int64 IdleTimeout;
    xhttpredirectconfig Redirect;
    xhttpretryconfig Retry;
    xhttpclientpoolconfig Pool;
    xtlsstreamconfig TlsStream;
    xhttpresumeconfig Resume;
    xhttpdecompressconfig Decompress;
    XL6XhttpCacheSettings Cache;
    bool SystemTrust;
} XL6XhttpClientConfig;

typedef struct XL6XhttpCallOptions {
    xhttp1targetform TargetForm;
    int64 Timeout;
    int64 IdleTimeout;
    uint64 ResponseBodyLimit;
    xhttpredirectmode Redirect;
    xhttpretryoptions Retry;
    xhttpproxymode ProxyMode;
    uint32 CookieFlags;
    xhttpdecompressmode Decompress;
    xhttpclientcachemode CacheMode;
} XL6XhttpCallOptions;

typedef struct XL6XhttpCallbackOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XhttpCallbackOwner;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientResultPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientFuturePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6XhttpClientShutdownPolicy;

typedef bool (*XL6XhttpResolverVisit)(xhttpclient*, void*);
bool xl6XhttpWithResolverContext(xvalue*, xvalue*, const XL6XhttpClientConfig*, xvalue*,
    XL6XhttpResolverVisit, void*);

static inline bool xl6XhttpWithResolver(xvalue* engine, xvalue* resolver, const XL6XhttpClientConfig* config,
    XL6XhttpResolverVisit visit, void* data)
{
    return xl6XhttpWithResolverContext(engine, resolver, config, NULL, visit, data);
}

int xl6XhttpClientOpen(xvalue* engine, const XL6XhttpClientConfig* config, xhttpclient** output);
int xl6XhttpClientOpenTls(xvalue* engine, xvalue* context, xhttpclient** output);
int xl6XhttpClientOpenConfigured(xvalue* engine, const XL6XhttpClientConfig* config,
    xvalue* context, xvalue* proxy, xcookiejar* cookies, xhttpcache* cache, xhttpclient** output);

/* Only the client loan ends here. Successful submissions own their work
 * independently, just as they do after a normal client drain and close. */
static inline bool xl6XhttpVisitClient(xhttpclient* client, XL6XhttpResolverVisit visit, void* data)
{
    bool ok = visit(client, data);
    xerror* cause = xrtTakeError();
    if (ok) ok = xrtHttpClientDrain(client);
    if (!ok) (void)xrtHttpClientAbort(client);
    xrtHttpClientDestroy(client);
    if (cause) xrtSetErrorTake(cause);
    if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return ok;
}

static inline bool xl6XhttpScopedClient(xvalue* engine, XL6XhttpResolverVisit visit, void* data)
{
    xhttpclient* client = NULL;
    if (xl6XhttpClientOpen(engine, NULL, &client) != 0) return false;
    return xl6XhttpVisitClient(client, visit, data);
}

static inline bool xl6XhttpScopedClientTls(xvalue* engine, xvalue* context,
    XL6XhttpResolverVisit visit, void* data)
{
    xhttpclient* client = NULL;
    if (xl6XhttpClientOpenTls(engine, context, &client) != 0) return false;
    return xl6XhttpVisitClient(client, visit, data);
}

int xl6XhttpClientDoAsync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xvalue* proxy, xstrview customTarget,
    xbytesview cookiePartition, xbytesview cachePartition, xfuture** output);
int xl6XhttpClientDoSync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xvalue* proxy, xstrview customTarget,
    xbytesview cookiePartition, xbytesview cachePartition, xhttpresult** output);

static inline int xl6XhttpClientOpenPolicy(xvalue* engine, const XL6XhttpClientConfig* config,
    xcookiejar* cookies, xhttpcache* cache, xhttpclient** output)
{
    return xl6XhttpClientOpenConfigured(engine, config, NULL, NULL, cookies, cache, output);
}

static inline int xl6XhttpClientOpenContext(xvalue* engine, const XL6XhttpClientConfig* config,
    xvalue* context, xcookiejar* cookies, xhttpcache* cache, xhttpclient** output)
{
    return xl6XhttpClientOpenConfigured(engine, config, context, NULL, cookies, cache, output);
}

static inline int xl6XhttpClientOpenProxy(xvalue* engine, const XL6XhttpClientConfig* config,
    xvalue* proxy, xcookiejar* cookies, xhttpcache* cache, xhttpclient** output)
{
    return xl6XhttpClientOpenConfigured(engine, config, NULL, proxy, cookies, cache, output);
}

static inline int xl6XhttpClientDoConfiguredAsync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xstrview customTarget, xbytesview cookiePartition,
    xbytesview cachePartition, xfuture** output)
{
    return xl6XhttpClientDoAsync(client, request, options, NULL, customTarget, cookiePartition, cachePartition, output);
}

static inline int xl6XhttpClientDoConfiguredSync(xhttpclient* client, const xhttprequest* request,
    const XL6XhttpCallOptions* options, xstrview customTarget, xbytesview cookiePartition,
    xbytesview cachePartition, xhttpresult** output)
{
    return xl6XhttpClientDoSync(client, request, options, NULL, customTarget, cookiePartition, cachePartition, output);
}

static inline XL6XhttpCacheSettings xl6XhttpCacheSettings(const xhttpclientcacheconfig* cache)
{
    return (XL6XhttpCacheSettings){cache->MaxBody, cache->HeuristicMax, cache->MaxRanges,
        cache->HeuristicPercent, cache->Shared, cache->Heuristic, cache->Strict};
}

static inline void xl6XhttpClientCacheDefaults(XL6XhttpCacheSettings* output)
{
    xhttpclientcacheconfig cache;
    xrtHttpClientCacheConfigInit(&cache);
    *output = xl6XhttpCacheSettings(&cache);
}

static inline uint32 xl6XhttpClientProxyDefaults(void)
{
    xhttpproxyoptions proxy;
    xrtHttpProxyOptionsInit(&proxy);
    return proxy.Mode;
}

static inline uint32 xl6XhttpClientCookieDefaults(void)
{
    xhttpcookieoptions cookie;
    xrtHttpCookieOptionsInit(&cookie);
    return cookie.Flags;
}

static inline uint32 xl6XhttpClientCacheModeDefaults(void)
{
    xhttpclientcacheoptions cache;
    xrtHttpClientCacheOptionsInit(&cache);
    return cache.Mode;
}

static inline void xl6XhttpClientConfigInit(XL6XhttpClientConfig* output)
{
    xhttpclientconfig config;
    xrtHttpClientConfigInit(&config);
    *output = (XL6XhttpClientConfig){
        .Stream = config.Call, .Exchange = config.Exchange, .Timeout = config.Timeout,
        .IdleTimeout = config.IdleTimeout, .Redirect = config.Redirect, .Retry = config.Retry,
        .Pool = config.Pool, .TlsStream = config.TlsStream, .Resume = config.Resume,
        .Decompress = config.Decompress, .Cache = xl6XhttpCacheSettings(&config.Cache),
        .SystemTrust = config.SystemTrust
    };
}

static inline XL6XhttpCallOptions xl6XhttpCallOptions(const xhttpcalloptions* options)
{
    return (XL6XhttpCallOptions){
        .TargetForm = options->Request.TargetForm, .Timeout = options->Timeout,
        .IdleTimeout = options->IdleTimeout, .ResponseBodyLimit = options->ResponseBodyLimit,
        .Redirect = options->Redirect, .Retry = options->Retry, .ProxyMode = options->Proxy.Mode,
        .CookieFlags = options->Cookies.Flags, .Decompress = options->Decompress, .CacheMode = options->Cache.Mode
    };
}

static inline void xl6XhttpCallOptionsInit(XL6XhttpCallOptions* output)
{
    xhttpcalloptions options;
    xrtHttpCallOptionsInit(&options);
    *output = xl6XhttpCallOptions(&options);
}

static inline const xhttpcalloptions* xl6XhttpCallNativeOptions(const XL6XhttpCallOptions* options,
    xstrview target, xhttpcalloptions* native)
{
    if (!options) return NULL;
    xrtHttpCallOptionsInit(native);
    native->Request.TargetForm = options->TargetForm;
    if (target.Size) native->Request.CustomTarget = target;
    native->Timeout = options->Timeout;
    native->IdleTimeout = options->IdleTimeout;
    native->ResponseBodyLimit = options->ResponseBodyLimit;
    native->Redirect = options->Redirect;
    native->Retry = options->Retry;
    native->Proxy.Mode = options->ProxyMode;
    native->Cookies.Flags = options->CookieFlags;
    native->Decompress = options->Decompress;
    native->Cache.Mode = options->CacheMode;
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

static inline int xl6XhttpClientResumeStats(const xhttpclient* client, xhttpresumestats* output)
{
    return xrtHttpClientResumeStats(client, output);
}

static inline int xl6XhttpClientProxyInfo(const xhttpclient* client, bool* present,
    uint32* type, xbytesview* host, uint16* port, uint32* auth)
{
    const xnetproxy* proxy = xrtHttpClientProxy(client);
    *present = proxy != NULL;
    *type = 0;
    *host = (xbytesview){0};
    *port = 0;
    *auth = 0;
    if (!proxy) return 0;
    xnetproxyinfo info;
    if (!xrtNetProxyInfo(proxy, &info)) return -1;
    *type = info.Type;
    *host = (xbytesview){(const uint8*)info.Host.Data, info.Host.Size};
    *port = info.Port;
    *auth = info.Auth;
    return 0;
}

static inline int xl6XhttpClientCookieJar(const xhttpclient* client, xcookiejar** output)
{
    xcookiejar* jar = xrtHttpClientCookieJar(client);
    *output = jar ? xrtCookieJarRetain(jar) : NULL;
    return !jar || *output ? 0 : -1;
}

static inline int xl6XhttpClientCache(const xhttpclient* client, xhttpcache** output)
{
    xhttpcache* cache = xrtHttpClientCache(client);
    *output = cache ? xrtHttpCacheRetain(cache) : NULL;
    return !cache || *output ? 0 : -1;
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
