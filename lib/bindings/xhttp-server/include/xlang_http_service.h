#ifndef XLANG_HTTP_SERVICE_H
#define XLANG_HTTP_SERVICE_H

#include "xlang_xhttp_server_runtime.h"
#include <string.h>

/* Package-local XLIR identities with the original XRT layout. */
typedef xnetstreamconfig XL6HttpServerStreamConfig;

/* Public event numbers shared with the binding ABI check. */
enum XL6HttpTunnelKind {
    HTTP_TUNNEL_OPEN, HTTP_TUNNEL_READ, HTTP_TUNNEL_END, HTTP_TUNNEL_HIGH_WATER,
    HTTP_TUNNEL_WRITABLE, HTTP_TUNNEL_DRAIN, HTTP_TUNNEL_CLOSE, HTTP_TUNNEL_FAILED
};

typedef struct XL6ReplyJob XL6ReplyJob;
typedef struct XL6ReplyQueue XL6ReplyQueue;
extern const XL6_ForeignViewDescriptorV1 xl6JobPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6QueuePolicy;
void xl6JobDrop(XL6ReplyJob*);
void xl6QueueDrop(XL6ReplyQueue*);
size_t xl6QueueCount(XL6ReplyQueue*);
int xl6JobStream(XL6ReplyJob*, xhttpbodystream**);
int xl6JobStreamWithConfig(XL6ReplyJob*, const xhttpbodystreamconfig*, xhttpbodystream**);

typedef struct XL6EventPair XL6EventPair;
extern const XL6_ForeignViewDescriptorV1 xl6EventPairPolicy;
int xl6EventPairCreate(const xhttpbodystreamconfig*, XL6EventPair**);
int xl6EventPairReply(XL6EventPair*, xhttpreply**);
int xl6EventPairProducer(XL6EventPair*, xhttpbodystream**);
void xl6EventPairDrop(XL6EventPair*);
int xl6QueueOpen(size_t, XL6ReplyQueue**);
bool xl6QueueSubmit(XL6ReplyQueue*, xhttpconn*, xstrview);
int xl6QueueTake(XL6ReplyQueue*, XL6ReplyJob**);
xstrview xl6JobText(const XL6ReplyJob*);
bool xl6JobCancelled(const XL6ReplyJob*);
bool xl6JobReply(XL6ReplyJob*, uint16, xstrview, xbytesview, xstrview);

typedef struct XL6HttpListenConfig {
    xnetstreamconfig Stream;
    uint64 Affinity;
    uint32 AcceptConcurrency, AcceptQueueLimit;
    int Backlog;
    xnetacceptdistribution Distribution;
    bool ReuseAddress, ReusePort, ExclusiveAddress, IPv6Only;
} XL6HttpListenConfig;

typedef struct XL6HttpServiceConfig {
    xhttp1serverconfig Http1;
    size_t WriteSize;
    int64 HeaderTimeout, BodyTimeout, RequestTimeout, IdleTimeout, WriteTimeout;
    size_t MaxConnections, MaxInformations;
    uint32 AcceptQueueLimit;
    bool SharedPort, ReusePort;
    XL6HttpListenConfig Listen;
} XL6HttpServiceConfig;

typedef struct XL6HttpServiceOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6HttpServiceOwner;

typedef struct XL6HttpServiceHandlers {
    void (*Request)(xhttpserver*, xhttpconn*, const xhttpserverrequest*, void*);
    void (*Shutdown)(xhttpserver*, void*);
    void* Data;
} XL6HttpServiceHandlers;

/* Notifications may be server-wide. A connection is available only
 * for the lifetime of the current callback, and may be NULL on error. */
enum XL6HttpNoticeKind { HTTP_SERVICE_OPEN, HTTP_SERVICE_CLOSE, HTTP_SERVICE_ERROR };
typedef struct XL6HttpNotice {
    xhttpconn* Connection;
    const xerror* Error;
    int Kind, Result;
} XL6HttpNotice;
static inline int xl6HttpNoticeKind(XL6HttpNotice* n) { return n->Kind; }
static inline int xl6HttpNoticeResult(XL6HttpNotice* n) { return n->Result; }
static inline xhttpconn* xl6HttpNoticeConnection(XL6HttpNotice* n) { return n->Connection; }
bool xl6HttpNoticeError(XL6HttpNotice*);

typedef uint32 (*XL6HttpHeadersProc)(xhttpserver*, xhttpconn*, const xhttpserverrequest*, void*);
typedef bool (*XL6HttpBodyProc)(xhttpserver*, xhttpconn*, const xhttpserverrequest*, const xbytesview*, void*);
typedef void (*XL6HttpNoticeProc)(xhttpserver*, XL6HttpNotice*, void*);
typedef struct XL6HttpEventHandlers {
    void (*Request)(xhttpserver*, xhttpconn*, const xhttpserverrequest*, void*);
    XL6HttpHeadersProc Headers;
    XL6HttpBodyProc Body;
    XL6HttpNoticeProc Notice;
    void (*Shutdown)(xhttpserver*, void*);
    void* Data;
} XL6HttpEventHandlers;
typedef struct XL6HttpEventSet XL6HttpEventSet;
extern const XL6_ForeignViewDescriptorV1 xl6HttpEventSetPolicy;
int xl6HttpEventSetOpen(const XL6HttpEventHandlers*, const XL6HttpServiceOwner*, XL6HttpEventSet**);
void xl6HttpEventSetDrop(XL6HttpEventSet*);
typedef struct XL6HttpListenerList XL6HttpListenerList;
extern const XL6_ForeignViewDescriptorV1 xl6HttpListenerListPolicy;
int xl6HttpListenerListOpen(XL6HttpListenerList**);
void xl6HttpListenerListDrop(XL6HttpListenerList*);
bool xl6HttpListenerListAdd(XL6HttpListenerList*, xvalue*, const XL6HttpListenConfig*);
size_t xl6HttpListenerListCount(const XL6HttpListenerList*);

int xl6HttpStartListed(xhttpserverrouter*, xhttpservermux*, xvalue*,
    const XL6HttpListenerList*, const XL6HttpServiceConfig*, xvalue*, xvalue*,
    const XL6HttpServiceHandlers*, const XL6HttpServiceOwner*, XL6HttpEventSet*, xhttpserver**);

static inline int xl6HttpServiceStartListed(xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config,
    const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, NULL, engine, list, config, NULL, NULL,
        handlers, owner, NULL, output);
}

static inline int xl6HttpServiceStartListedTls(xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options,
    const XL6HttpServiceHandlers* handlers, const XL6HttpServiceOwner* owner, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, NULL, engine, list, config, context, options,
        handlers, owner, NULL, output);
}
#define xl6HttpServiceStartListedTlsWithOptions xl6HttpServiceStartListedTls

static inline int xl6HttpServiceStartListedEvents(xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, NULL, engine, list, config, NULL, NULL,
        NULL, NULL, events, output);
}

static inline int xl6HttpServiceStartListedEventsTls(xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, NULL, engine, list, config, context, options,
        NULL, NULL, events, output);
}
#define xl6HttpServiceStartListedEventsTlsWithOptions xl6HttpServiceStartListedEventsTls

static inline int xl6HttpServerRouterStartListed(xhttpserverrouter* router, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return xl6HttpStartListed(router, NULL, engine, list, config, NULL, NULL,
        NULL, NULL, NULL, output);
}

static inline int xl6HttpServerRouterStartListedTls(xhttpserverrouter* router, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return xl6HttpStartListed(router, NULL, engine, list, config, context, options,
        NULL, NULL, NULL, output);
}
#define xl6HttpServerRouterStartListedTlsWithOptions xl6HttpServerRouterStartListedTls

static inline int xl6HttpServerRouterStartListedEvents(xhttpserverrouter* router, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(router, NULL, engine, list, config, NULL, NULL,
        NULL, NULL, events, output);
}

static inline int xl6HttpServerRouterStartListedEventsTls(xhttpserverrouter* router, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(router, NULL, engine, list, config, context, options,
        NULL, NULL, events, output);
}
#define xl6HttpServerRouterStartListedEventsTlsWithOptions xl6HttpServerRouterStartListedEventsTls

static inline int xl6HttpServerMuxStartListed(xhttpservermux* mux, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, mux, engine, list, config, NULL, NULL,
        NULL, NULL, NULL, output);
}

static inline int xl6HttpServerMuxStartListedTls(xhttpservermux* mux, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, mux, engine, list, config, context, options,
        NULL, NULL, NULL, output);
}
#define xl6HttpServerMuxStartListedTlsWithOptions xl6HttpServerMuxStartListedTls

static inline int xl6HttpServerMuxStartListedEvents(xhttpservermux* mux, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, mux, engine, list, config, NULL, NULL,
        NULL, NULL, events, output);
}

static inline int xl6HttpServerMuxStartListedEventsTls(xhttpservermux* mux, xvalue* engine,
    const XL6HttpListenerList* list, const XL6HttpServiceConfig* config, xvalue* context, xvalue* options,
    XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartListed(NULL, mux, engine, list, config, context, options,
        NULL, NULL, events, output);
}
#define xl6HttpServerMuxStartListedEventsTlsWithOptions xl6HttpServerMuxStartListedEventsTls

int xl6HttpStartWithEvents(xhttpserverrouter*, xhttpservermux*, bool,
    xvalue*, xvalue*, const XL6HttpServiceConfig*, xvalue*, xvalue*, XL6HttpEventSet*, xhttpserver**);

static inline int xl6HttpServiceStartEvents(xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, NULL, false, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServiceStartEventsTls(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, NULL, false, engine, address, config, context, options, events, output);
}
#define xl6HttpServiceStartEventsTlsWithOptions xl6HttpServiceStartEventsTls
static inline int xl6HttpServiceStartManyEvents(xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, NULL, true, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServiceStartManyEventsTls(xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, NULL, true, engine, address, config, context, options, events, output);
}
#define xl6HttpServiceStartManyEventsTlsWithOptions xl6HttpServiceStartManyEventsTls

static inline int xl6HttpServerRouterStartEvents(xhttpserverrouter* router, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(router, NULL, false, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServerRouterStartEventsTls(xhttpserverrouter* router, xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(router, NULL, false, engine, address, config, context, options, events, output);
}
#define xl6HttpServerRouterStartEventsTlsWithOptions xl6HttpServerRouterStartEventsTls
static inline int xl6HttpServerRouterStartManyEvents(xhttpserverrouter* router, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(router, NULL, true, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServerRouterStartManyEventsTls(xhttpserverrouter* router, xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(router, NULL, true, engine, address, config, context, options, events, output);
}
#define xl6HttpServerRouterStartManyEventsTlsWithOptions xl6HttpServerRouterStartManyEventsTls

static inline int xl6HttpServerMuxStartEvents(xhttpservermux* mux, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, mux, false, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServerMuxStartEventsTls(xhttpservermux* mux, xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, mux, false, engine, address, config, context, options, events, output);
}
#define xl6HttpServerMuxStartEventsTlsWithOptions xl6HttpServerMuxStartEventsTls
static inline int xl6HttpServerMuxStartManyEvents(xhttpservermux* mux, xvalue* engine, xvalue* address,
    const XL6HttpServiceConfig* config, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, mux, true, engine, address, config, NULL, NULL, events, output);
}
static inline int xl6HttpServerMuxStartManyEventsTls(xhttpservermux* mux, xvalue* engine, xvalue* address, const XL6HttpServiceConfig* config, xvalue* context,
    xvalue* options, XL6HttpEventSet* events, xhttpserver** output)
{
    return xl6HttpStartWithEvents(NULL, mux, true, engine, address, config, context, options, events, output);
}
#define xl6HttpServerMuxStartManyEventsTlsWithOptions xl6HttpServerMuxStartManyEventsTls

typedef struct XL6HttpRequestSlot XL6HttpRequestSlot;

typedef struct XL6HttpRouteParams {
    const xhttprouteparam* Items;
    size_t Count;
} XL6HttpRouteParams;
typedef void (*XL6HttpRouteHandler)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, void*);
typedef uint32 (*XL6HttpRouteHeaders)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, void*);
typedef bool (*XL6HttpRouteBody)(xhttpserver*, xhttpconn*, const xhttpserverrequest*,
    const XL6HttpRouteParams*, const xbytesview*, void*);
typedef struct XL6HttpRouteHandlers {
    XL6HttpRouteHandler Request;
    XL6HttpRouteHeaders Headers;
    XL6HttpRouteBody Body;
    void (*Release)(void*);
    void* Data;
} XL6HttpRouteHandlers;

extern const XL6_ForeignViewDescriptorV1 xl6HttpServerRouterPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6HttpServicePolicy;
extern const XL6_ForeignViewDescriptorV1 xl6HttpServiceWaitPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6HttpRequestSlotPolicy;

#define xl6HttpServiceWaitDrop xrtFutureDestroy
#define xl6HttpServiceWaitFor xrtFutureWaitFor
#define xl6HttpServiceWaitCancel xrtFutureCancel
#define xl6HttpServiceRequestMethod xrtHttpServerRequestMethod
#define xl6HttpServiceRequestBody xrtHttpServerRequestBody
#define xl6HttpServiceRequestBodyBytes xrtHttpServerRequestBodyBytes
#define xl6HttpServiceRequestDrop xrtHttpServerRequestDestroy

int xl6HttpRequestSlotOpen(XL6HttpRequestSlot**);
void xl6HttpRequestSlotDrop(XL6HttpRequestSlot*);
int xl6HttpRequestSlotTake(XL6HttpRequestSlot*, xhttpserverrequest**);
bool xl6HttpRequestRetainInto(const xhttpserverrequest*, XL6HttpRequestSlot*);

void xl6HttpServiceConfigInit(XL6HttpServiceConfig*);
int xl6HttpServiceStart(xvalue*, xvalue*, const XL6HttpServiceConfig*, const XL6HttpServiceHandlers*,
    const XL6HttpServiceOwner*, xhttpserver**);
int xl6HttpServiceStartTls(xvalue*, xvalue*, const XL6HttpServiceConfig*, xvalue*, xvalue*,
    const XL6HttpServiceHandlers*, const XL6HttpServiceOwner*, xhttpserver**);
#define xl6HttpServiceStartTlsWithOptions xl6HttpServiceStartTls
int xl6HttpServiceStartMany(xvalue*, xvalue*, const XL6HttpServiceConfig*, const XL6HttpServiceHandlers*,
    const XL6HttpServiceOwner*, xhttpserver**);
int xl6HttpServiceStartManyTls(xvalue*, xvalue*, const XL6HttpServiceConfig*, xvalue*, xvalue*,
    const XL6HttpServiceHandlers*, const XL6HttpServiceOwner*, xhttpserver**);
#define xl6HttpServiceStartManyTlsWithOptions xl6HttpServiceStartManyTls
void xl6HttpServiceDropStartup(xhttpserver*);

typedef struct XL6HttpRouteMethods {
    const xstrview* Items;
    size_t Count;
} XL6HttpRouteMethods;
typedef void (*XL6HttpRouteVisitor)(const XL6HttpRouteParams*, void*);
typedef void (*XL6HttpMethodsVisitor)(const XL6HttpRouteMethods*, void*);
extern const XL6_ForeignViewDescriptorV1 xl6HttpRouterPolicy;

static inline int xl6HttpRouteValidate(xstrview pattern, size_t* count)
{
    return xrtHttpRouteValidate(pattern, count) ? 0 : -1;
}

static inline int xl6HttpRouterOpen(const xhttprouterconfig* config, xhttprouter** output)
{
    *output = xrtHttpRouterCreate(config);
    return *output ? 0 : -1;
}

typedef bool (*XL6HttpScopedRouterVisit)(xhttprouter*, void*);

/* The callback borrows the index until it returns. Drop it on every exit,
   keeping the original reason if building or querying the index failed. */
static inline bool xl6HttpRouterScoped(const xhttprouterconfig* config,
    XL6HttpScopedRouterVisit visit, void* data)
{
    xhttprouter* router = xrtHttpRouterCreate(config);
    if (!router) return false;
    bool ok = visit(router, data);
    xerror* cause = xrtTakeError();
    xrtHttpRouterDestroy(router);
    if (cause) xrtSetErrorTake(cause);
    if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_STATE);
    return ok;
}

/* The native router stores this opaque tag without dereferencing or retaining it. */
static inline bool xl6HttpRouterAdd(xhttprouter* router, xstrview method, xstrview pattern, size_t tag)
{
    _Static_assert(sizeof(uintptr_t) == sizeof(size_t), "route tag width");
    return xrtHttpRouterAdd(router, method, pattern, (ptr)(uintptr_t)tag);
}

static inline xbytesview xl6HttpRouteNameAt(const XL6HttpRouteParams* params, size_t index)
{
    if (index >= params->Count) return (xbytesview){0};
    xstrview name = params->Items[index].Name;
    return (xbytesview){(const uint8*)name.Data, name.Size};
}

static inline xbytesview xl6HttpRouteValueAt(const XL6HttpRouteParams* params, size_t index)
{
    if (index >= params->Count) return (xbytesview){0};
    xstrview value = params->Items[index].Value;
    return (xbytesview){(const uint8*)value.Data, value.Size};
}

static inline xbytesview xl6HttpMethodAt(const XL6HttpRouteMethods* methods, size_t index)
{
    if (index >= methods->Count) return (xbytesview){0};
    xstrview name = methods->Items[index];
    return (xbytesview){(const uint8*)name.Data, name.Size};
}

int xl6HttpRouteMatch(xstrview, xstrview, size_t, XL6HttpRouteVisitor, void*, int*, size_t*);
/* A zero-capacity match still identifies the route on MORE. Keep all
   borrowed text inside this call. Misses have no associated flags or tag. */
static inline int xl6HttpRouterProbe(const xhttprouter* router, xstrview method, xstrview path,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    xhttproutermatch match;
    *status = xrtHttpRouterMatch(router, method, path, NULL, 0, count, &match);
    if (*status == XHTTP_ROUTER_ERROR) return -1;
    *flags = match.Flags;
    *tag = (size_t)(uintptr_t)match.Value;
    return 0;
}

int xl6HttpRouterMatch(const xhttprouter*, xstrview, xstrview, size_t, XL6HttpRouteVisitor, void*,
    int*, size_t*, uint32*, xstrview*, xstrview*, size_t*);

/* Reuse the matcher's scratch storage, without copying the registered
   method and pattern into language strings when only captures are needed. */
static inline int xl6HttpRouterVisit(const xhttprouter* router, xstrview method,
    xstrview path, size_t capacity, XL6HttpRouteVisitor visit, void* user,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    xstrview registered, pattern;
    *count = *tag = 0;
    *flags = 0;
    return xl6HttpRouterMatch(router, method, path, capacity, visit, user,
        status, count, flags, &registered, &pattern, tag);
}

int xl6HttpRouterMethods(const xhttprouter*, xstrview, size_t, XL6HttpMethodsVisitor, void*, int*, size_t*);

/* An invalid path or template is an expected result when inspecting input.
 * Only consume XERR_VALUE returned by the native matcher. In particular, a
 * visitor exception and a storage failure must still reach the caller. */
static inline int xl6HttpInputStatus(int result, int status, int invalid)
{
    if (result && status == invalid && xrtErrorKind(xrtGetError()) == XERR_VALUE) {
        xrtClearError();
        return 0;
    }
    return result;
}

static inline int xl6HttpTryRoute(xstrview pattern, xstrview path, size_t capacity,
    XL6HttpRouteVisitor visit, void* user, int* status, size_t* count)
{
    *count = 0;
    *status = XHTTP_ROUTE_ERROR;
    int result = xl6HttpRouteMatch(pattern, path, capacity, visit, user, status, count);
    return xl6HttpInputStatus(result, *status, XHTTP_ROUTE_ERROR);
}

static inline int xl6HttpTryRouteBytes(xstrview pattern, xbytesview path, size_t capacity,
    XL6HttpRouteVisitor visit, void* user, int* status, size_t* count)
{
    xstrview raw = {(const char*)path.Data, path.Size};
    return xl6HttpTryRoute(pattern, raw, capacity, visit, user, status, count);
}

/* A try operation handles malformed paths only. A bad method or router
 * state, a failed allocation and a visitor error keep their usual meaning. */
static inline int xl6HttpTryProbe(const xhttprouter* router, xstrview method, xstrview path,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    *count = *tag = 0;
    *flags = 0;
    int result = xl6HttpRouterProbe(router, method, path, status, count, flags, tag);
    return xl6HttpInputStatus(result, *status, XHTTP_ROUTER_ERROR);
}

static inline int xl6HttpTryProbeBytes(const xhttprouter* router, xstrview method, xbytesview path,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    xstrview raw = {(const char*)path.Data, path.Size};
    return xl6HttpTryProbe(router, method, raw, status, count, flags, tag);
}

static inline int xl6HttpTryVisit(const xhttprouter* router, xstrview method,
    xstrview path, size_t capacity, XL6HttpRouteVisitor visit, void* user,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    *status = XHTTP_ROUTER_ERROR;
    int result = xl6HttpRouterVisit(router, method, path, capacity, visit, user,
        status, count, flags, tag);
    return xl6HttpInputStatus(result, *status, XHTTP_ROUTER_ERROR);
}

static inline int xl6HttpTryVisitBytes(const xhttprouter* router, xstrview method,
    xbytesview path, size_t capacity, XL6HttpRouteVisitor visit, void* user,
    int* status, size_t* count, uint32* flags, size_t* tag)
{
    xstrview raw = {(const char*)path.Data, path.Size};
    return xl6HttpTryVisit(router, method, raw, capacity, visit, user, status, count, flags, tag);
}

static inline int xl6HttpTryMethods(const xhttprouter* router, xstrview path, size_t capacity,
    XL6HttpMethodsVisitor visit, void* user, int* status, size_t* count)
{
    *count = 0;
    *status = XHTTP_ROUTER_ERROR;
    int result = xl6HttpRouterMethods(router, path, capacity, visit, user, status, count);
    return xl6HttpInputStatus(result, *status, XHTTP_ROUTER_ERROR);
}

static inline int xl6HttpTryMethodsBytes(const xhttprouter* router, xbytesview path, size_t capacity,
    XL6HttpMethodsVisitor visit, void* user, int* status, size_t* count)
{
    xstrview raw = {(const char*)path.Data, path.Size};
    return xl6HttpTryMethods(router, raw, capacity, visit, user, status, count);
}

static inline bool xl6HttpMethodMatches(const XL6HttpRouteMethods* methods, size_t index, xstrview name)
{
    return index < methods->Count && xrtStrEqual(methods->Items[index], name);
}

static inline int xl6HttpServerRouterOpen(const xhttprouterconfig* config, xhttpserverrouter** output)
{
    *output = xrtHttpServerRouterCreate(config);
    return *output ? 0 : -1;
}

static inline int xl6HttpServerRouterRetain(xhttpserverrouter* router, xhttpserverrouter** output)
{
    *output = xrtHttpServerRouterRef(router);
    return *output ? 0 : -1;
}

/* The native lookup may return a descriptor in unaligned storage.
   Only its spans are borrowed and only inside the current route callback. */
static inline bool xl6HttpFindParam(const XL6HttpRouteParams* params,
    xstrview name, xhttprouteparam* field)
{
    const void* found = xrtHttpRouteParam(params->Items, params->Count, name);
    if (!found) return false;
    memcpy(field, found, sizeof(*field));
    return true;
}

static inline xbytesview xl6HttpParamName(const xhttprouteparam* field)
{
    return (xbytesview){(const uint8*)field->Name.Data, field->Name.Size};
}

static inline xbytesview xl6HttpParamValue(const xhttprouteparam* field)
{
    return (xbytesview){(const uint8*)field->Value.Data, field->Value.Size};
}

static inline size_t xl6HttpParamSize(const xhttprouteparam* field)
{
    return field->Value.Size;
}

static inline bool xl6HttpParamEquals(const xhttprouteparam* field, xstrview value)
{
    return xrtStrEqual(field->Value, value);
}

static inline xbytesview xl6HttpRouteValue(const XL6HttpRouteParams* params, xstrview name)
{
    xhttprouteparam field;
    return xl6HttpFindParam(params, name, &field) ? xl6HttpParamValue(&field) : (xbytesview){0};
}

static inline int xl6HttpRouteValueInto(const XL6HttpRouteParams* params,
    xstrview name, void* output, size_t capacity, size_t* needed)
{
    xhttprouteparam field;
    *needed = 0;
    if (!xl6HttpFindParam(params, name, &field)) return XHTTP_ROUTE_MISS;
    *needed = field.Value.Size;
    if (*needed > capacity) return XHTTP_ROUTE_MORE;
    if (*needed) memmove(output, field.Value.Data, *needed);
    return XHTTP_ROUTE_MATCH;
}

static inline bool xl6HttpRouteEquals(const XL6HttpRouteParams* params,
    xstrview name, xstrview value)
{
    xhttprouteparam field;
    return xl6HttpFindParam(params, name, &field) && xl6HttpParamEquals(&field, value);
}

typedef void (*XL6HttpParamVisitor)(const xhttprouteparam*, void*);

static inline bool xl6HttpVisitParam(const XL6HttpRouteParams* params, xstrview name,
    XL6HttpParamVisitor visit, void* data)
{
    xhttprouteparam field;
    if (!xl6HttpFindParam(params, name, &field)) return false;
    visit(&field, data);
    return true;
}

bool xl6HttpServerRoute(xhttpserverrouter*, xstrview, xstrview, XL6HttpRouteHandler, void*, const XL6HttpServiceOwner*);
bool xl6HttpServerRouteEvents(xhttpserverrouter*, xstrview, xstrview, const XL6HttpRouteHandlers*, const XL6HttpServiceOwner*);
static inline xbytesview xl6HttpRequestChunkBytes(const xbytesview* chunk) { return *chunk; }
int xl6HttpRouterObserve(xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*, const xhttpserverevents*, xhttpserver**);
int xl6HttpServerRouterStart(xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*, xhttpserver**);
int xl6HttpServerRouterStartTls(xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*,
    xvalue*, xvalue*, xhttpserver**);
#define xl6HttpServerRouterStartTlsWithOptions xl6HttpServerRouterStartTls
int xl6HttpServerRouterStartMany(xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*, xhttpserver**);
int xl6HttpServerRouterStartManyTls(xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*,
    xvalue*, xvalue*, xhttpserver**);
#define xl6HttpServerRouterStartManyTlsWithOptions xl6HttpServerRouterStartManyTls

static inline uint32 xl6HttpServiceState(const xhttpserver* service)
{
    return xrtHttpServerState(service);
}

static inline uint32 xl6HttpServiceConnectionState(const xhttpconn* connection)
{
    return xrtHttpConnState(connection);
}

static inline int xl6HttpServiceRetain(xhttpserver* service, xhttpserver** output)
{
    *output = xrtHttpServerRef(service);
    return *output ? 0 : -1;
}

/* The pinned connection owns its server. Promote that borrow before
 * handing an independently usable service reference back to the caller. */
static inline int xl6HttpConnectionRetainServer(const xhttpconn* connection, xhttpserver** output)
{
    return xl6HttpServiceRetain(xrtHttpConnServer(connection), output);
}

static inline int xl6HttpServiceRequestRetain(const xhttpserverrequest* request, xhttpserverrequest** output)
{
    *output = xrtHttpServerRequestRef((xhttpserverrequest*)request);
    return *output ? 0 : -1;
}

static inline int xl6HttpServiceLocalPort(const xhttpserver* service, size_t endpoint, uint16* port)
{
    xnetaddr address;
    if (!xrtHttpServerLocal(service, endpoint, &address)) return -1;
    *port = address.Port;
    return 0;
}

static inline int xl6HttpServiceStats(const xhttpserver* service, xhttpserverstats* output)
{
    return xrtHttpServerStats(service, output) ? 0 : -1;
}

static inline int xl6HttpServiceConnectionStats(const xhttpconn* connection, xhttpconnstats* output)
{
    return xrtHttpConnStats(connection, output) ? 0 : -1;
}

static inline int xl6HttpServiceWait(xhttpserver* service, xfuture** output)
{
    *output = xrtHttpServerWaitAsync(service);
    return *output ? 0 : -1;
}

static inline bool xl6HttpServiceRaiseFutureError(const xfuture* future)
{
    const xerror* error = xrtFutureError(future);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline int xl6HttpServiceWaitState(const xfuture* future)
{
    return xrtFutureState(future);
}

/* The callback borrows the stable error from its active service or
   connection call. Keep the error and its cause chain in the same scope. */
typedef void (*XL6HttpErrorVisitor)(const xerror*, void*);

static inline uint32 xl6HttpServiceErrorKind(const xerror* error)
{
    return (uint32)xrtErrorKind(error);
}

static inline bool xl6HttpVisitServiceError(const xhttpserver* service, XL6HttpErrorVisitor visit, void* user)
{
    const xerror* error = xrtHttpServerError(service);
    if (!error) return false;
    visit(error, user);
    return true;
}

static inline bool xl6HttpVisitConnectionError(const xhttpconn* connection, XL6HttpErrorVisitor visit, void* user)
{
    const xerror* error = xrtHttpConnError(connection);
    if (!error) return false;
    visit(error, user);
    return true;
}

static inline bool xl6HttpServiceRaiseCause(const xhttpserver* service)
{
    const xerror* error = xrtHttpServerError(service);
    if (!error) return true;
    xrtSetError(error);
    return false;
}

static inline int xl6HttpServiceReply(xhttpconn* connection, uint16 status, xstrview type, xbytesview body)
{
    return xrtHttpConnReply(connection, status, type, body);
}

int xl6HttpServiceReplyWithHeaders(xhttpconn*, uint16, xstrview, xbytesview, xstrview);

static inline xbytesview xl6HttpServiceRequestHeader(const xhttpserverrequest* request, xstrview name)
{
    const xhttpfield* field = xrtHttpServerRequestHeader(request, name);
    return field ? (xbytesview){(const uint8*)field->Value.Data, field->Value.Size} : (xbytesview){0};
}

static inline xbytesview xl6HttpServiceTarget(const xhttpserverrequest* request)
{
    xstrview target = xrtHttpServerRequestTarget(request);
    return (xbytesview){(const uint8*)target.Data, target.Size};
}

static inline xbytesview xl6HttpServiceTlsProtocol(xtlsstream* stream)
{
    xbytesview protocol = {0};
    xtlssession* session = xrtTlsStreamSession(stream);
    if (session) (void)xrtTlsSessionProtocol(session, &protocol);
    return protocol;
}

static inline uint32 xl6HttpServiceTlsVersion(xtlsstream* stream)
{
    xtlssession* session = xrtTlsStreamSession(stream);
    return session ? xrtTlsSessionVersion(session) : 0;
}

static inline uint32 xl6HttpServiceTlsCipher(xtlsstream* stream)
{
    xtlssession* session = xrtTlsStreamSession(stream);
    return session ? xrtTlsSessionCipher(session) : 0;
}

#endif
