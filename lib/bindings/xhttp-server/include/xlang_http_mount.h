#ifndef XLANG_HTTP_MOUNT_H
#define XLANG_HTTP_MOUNT_H

#include "xlang_http_files.h"

typedef struct XL6HttpMount XL6HttpMount;
typedef struct XL6HttpSite XL6HttpSite;

extern const XL6_ForeignViewDescriptorV1 xl6HttpMountPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6HttpSitePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6HttpOpenFuturePolicy;

/* Borrow the provider defaults only until the language has copied each
   result. No pointer into the temporary configuration leaves this call. */
static inline void xl6HttpMountDefaults(xstrview* prefix, uint32* flags,
    xhttpstaticplanconfig* plan, xstrview* type, xstrview* cache, xstrview* boundary,
    size_t* count)
{
    xhttpstaticserveconfig config;
    xrtHttpStaticServeConfigInit(&config);
    *prefix = config.Path.Mount;
    *flags = config.Path.Flags;
    *plan = config.Reply.Plan;
    *type = config.Reply.ContentType;
    *cache = config.Reply.CacheControl;
    *boundary = config.Reply.Boundary;
    *count = config.IndexCount;
}

static inline xbytesview xl6HttpMountDefaultIndex(size_t index)
{
    xhttpstaticserveconfig config;
    xrtHttpStaticServeConfigInit(&config);
    if (index >= config.IndexCount) return (xbytesview){0};
    xstrview name = config.Indexes[index];
    return (xbytesview){(const uint8*)name.Data, name.Size};
}

int xl6HttpMountOpen(xvalue*, XL6HttpMount**);
void xl6HttpMountDrop(XL6HttpMount*);
bool xl6HttpMountConfigure(XL6HttpMount*, xstrview, uint32, const xhttpstaticplanconfig*,
    xstrview, xstrview, xstrview, const xstrview*, size_t);
bool xl6HttpMountTryDrain(XL6HttpMount*);
bool xl6HttpMountDrain(XL6HttpMount*);
int xl6HttpMountFile(XL6HttpMount*, xvalue*, const char*, xfuture**);
int xl6HttpMountReply(XL6HttpMount*, xvalue*, const xhttpserverrequest*, xfuture**);
#define xl6HttpMountReplyOwned xl6HttpMountReply
bool xl6HttpMountStart(XL6HttpMount*, uint32, size_t);
bool xl6HttpMountStartShared(XL6HttpMount*);
bool xl6HttpMountStop(XL6HttpMount*);
int xl6HttpMountSite(XL6HttpMount*, XL6HttpSite**);
void xl6HttpSiteDrop(XL6HttpSite*);
int xl6HttpSiteOpen(XL6HttpSite*, const char*, xfuture**);
int xl6HttpSiteReply(XL6HttpSite*, const xhttpserverrequest*, xfuture**);
#define xl6HttpSiteReplyOwned xl6HttpSiteReply
bool xl6HttpSiteServe(XL6HttpSite*, xhttpconn*);

int xl6HttpSiteOpenShared(XL6HttpSite*, xvalue*, const char*, xfuture**);
int xl6HttpSiteReplyShared(XL6HttpSite*, xvalue*, const xhttpserverrequest*, xfuture**);
#define xl6HttpSiteReplySharedOwned xl6HttpSiteReplyShared
bool xl6HttpSiteServeShared(XL6HttpSite*, xvalue*, xhttpconn*);

#define xl6HttpOpenFutureDrop xrtFutureDestroy
#define xl6HttpOpenFutureState xl6HttpServiceWaitState
#define xl6HttpOpenFutureWait xrtFutureWaitFor
#define xl6HttpOpenFutureCancel xrtFutureCancel
#define xl6HttpOpenFutureError xl6HttpServiceRaiseFutureError

/* The active Future owns the file for this read. No file reference escapes. */
static inline int xl6HttpOpenFutureSize(const xfuture* future, uint64* output)
{
    const xhttpstaticfile* file = xl6HttpFileResult(future);
    if (!file) return -1;
    *output = xrtHttpStaticFileSize(file);
    return 0;
}

static inline int xl6HttpOpenFutureResult(const xfuture* future, xhttpstaticfile** output)
{
    xhttpstaticfile* file = (xhttpstaticfile*)xl6HttpFileResult(future);
    return file ? xl6HttpStaticFileRetain(file, output) : -1;
}

#endif
