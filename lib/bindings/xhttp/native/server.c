#include "xlang_xhttp_server.h"

static bool destroyRequest(void* raw) { xrtHttpServerRequestDestroy(raw); return true; }
static bool destroyReply(void* raw) { xrtHttpReplyDestroy(raw); return true; }
static bool destroyExchange(void* raw) { xrtHttp1ServerExchangeDestroy(raw); return true; }
static bool destroyResponse(void* raw) { xrtHttp1ServerResponseDestroy(raw); return true; }

#define SERVER_POLICY(name, label, destroy) \
    const XL6_ForeignViewDescriptorV1 name = { \
        .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG, \
        .family = "xhttp." label, .watchAlignment = 1, .callAlignment = 1, .Destroy = destroy \
    }

/* A retained request has an atomic reference count and owns only its copied
 * data. An HTTP worker may exit before the host drains deferred closes. */
const XL6_ForeignViewDescriptorV1 xl6XhttpServerRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.server.request", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyRequest, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
SERVER_POLICY(xl6XhttpServerExchangePolicy, "server.exchange", destroyExchange);
SERVER_POLICY(xl6XhttpServerResponsePolicy, "server.response", destroyResponse);

struct XL6XhttpServerCookies {
    xhttpserverrequest* Request;
    size_t Count;
    xcookiepair Pairs[];
};

int xl6XhttpServerCookiesOpen(const xhttpserverrequest* request, XL6XhttpServerCookies** output)
{
    *output = NULL;
    size_t count;
    if (!xrtHttpServerRequestCookies(request, NULL, 0, &count)) return -1;
    if (count > (SIZE_MAX - sizeof(XL6XhttpServerCookies)) / sizeof(xcookiepair)) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    XL6XhttpServerCookies* cookies = xrtMalloc(sizeof(*cookies) + count * sizeof(*cookies->Pairs));
    if (!cookies) return -1;
    if (!xrtHttpServerRequestCookies(request, cookies->Pairs, count, &cookies->Count)) {
        xrtFree(cookies);
        return -1;
    }
    cookies->Request = xrtHttpServerRequestRef((xhttpserverrequest*)request);
    if (!cookies->Request) {
        xrtFree(cookies);
        return -1;
    }
    *output = cookies;
    return 0;
}

void xl6XhttpServerCookiesDrop(XL6XhttpServerCookies* cookies)
{
    if (!cookies) return;
    xrtHttpServerRequestDestroy(cookies->Request);
    xrtFree(cookies);
}

size_t xl6XhttpServerCookiesCount(const XL6XhttpServerCookies* cookies)
{
    return cookies->Count;
}

int xl6XhttpServerCookiesAt(const XL6XhttpServerCookies* cookies, size_t index, xbytesview* name, xbytesview* value)
{
    if (index >= cookies->Count) {
        xrtSetErrorKind(XERR_RANGE);
        return -1;
    }
    const xcookiepair* pair = &cookies->Pairs[index];
    *name = xl6XhttpAuthOptionalBytes(pair->Name);
    *value = xl6XhttpAuthOptionalBytes(pair->Value);
    return 0;
}

static bool destroyCookies(void* raw) { xl6XhttpServerCookiesDrop(raw); return true; }

SERVER_POLICY(xl6XhttpServerCookiesPolicy, "server.cookies", destroyCookies);
#undef SERVER_POLICY

static bool beginReply(void* raw, void* storage)
{
    XL6XhttpReplyCall* call = storage;
    call->Reply = raw;
    return true;
}

static bool endReply(void* storage)
{
    XL6XhttpReplyCall* call = storage;
    call->Reply = NULL;
    return true;
}

/* The container's address is stable while its Reply owns it. The foreign-view
 * directory retires these observations when it consumes the Reply reference. */
static bool watchReplyFields(void* raw, void* storage, void (*invalidate)(void*), void* user)
{
    (void)invalidate;
    (void)user;
    XL6XhttpReplyFieldWatch* watch = storage;
    watch->Fields = raw;
    return true;
}

static void unwatchReplyFields(void* storage)
{
    XL6XhttpReplyFieldWatch* watch = storage;
    watch->Fields = NULL;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpReplyPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.server.reply", .watchAlignment = 1, .Destroy = destroyReply,
    .callBytes = sizeof(XL6XhttpReplyCall), .callAlignment = _Alignof(XL6XhttpReplyCall),
    .CallBegin = beginReply, .CallEnd = endReply, .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY
};

const XL6_ForeignViewDescriptorV1 xl6XhttpReplyFieldsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.server.reply.fields",
    .watchBytes = sizeof(XL6XhttpReplyFieldWatch), .watchAlignment = _Alignof(XL6XhttpReplyFieldWatch),
    .Watch = watchReplyFields, .Unwatch = unwatchReplyFields, .callAlignment = 1
};

int xl6XhttpServerResponseSource(uint32 version, xbytesview method, uint32 flags, uint16 status,
    xbytesview reason, const xhttpheaders* headers, const xhttpheaders* trailers, xhttpbody* body,
    xhttp1serverresponse** output)
{
    xhttpresponsesource source = {0};
    source.Status = status;
    source.Reason = xl6XhttpBytesAsTextView(reason);
    source.Headers = xrtHttpHeadersData(headers);
    source.HeaderCount = xrtHttpHeadersCount(headers);
    source.Trailers = xrtHttpHeadersData(trailers);
    source.TrailerCount = xrtHttpHeadersCount(trailers);
    source.Body = body;
    source.BodyLength = xrtHttpBodyLength(body);
    *output = xrtHttpBridge1ServerResponsePrepareSource((xhttpversion)version,
        xl6XhttpBytesAsTextView(method), flags, &source);
    return *output ? 0 : -1;
}

/* Serialize in the same call that borrows the input bytes. The plan and
 * all its readers are gone before the generated caller unpins the input. */
int xl6XhttpServerResponseBytes(uint32 version, xbytesview method, uint32 flags, uint16 status,
    xbytesview reason, const xhttpheaders* headers, const xhttpheaders* trailers, xbytesview data,
    char** output, size_t* size)
{
    *output = NULL;
    *size = 0;
    xbuffer wire = {0};
    xhttp1serverresponse* response = NULL;
    xhttpbody* body = xrtHttpBodyBorrow(data);
    if (!body) return -1;
    if (xl6XhttpServerResponseSource(version, method, flags, status, reason, headers, trailers,
                                     body, &response) != 0) goto fail;
    for (;;) {
        xbytesview block;
        xhttp1serveroutputstatus step = xrtHttp1ServerResponseOutput(response, 65536, &block);
        if (step == XHTTP1_SERVER_OUTPUT_DONE || step == XHTTP1_SERVER_OUTPUT_TUNNEL) break;
        if (step != XHTTP1_SERVER_OUTPUT_DATA || !block.Size ||
            !xrtBufferAppend(&wire, block) || !xrtHttp1ServerResponseOutputConsume(response, block.Size))
            goto fail;
    }
    *output = (char*)xrtBufferTake(&wire, size, NULL);
    xrtHttp1ServerResponseDestroy(response);
    xrtHttpBodyDestroy(body);
    return *output ? 0 : -1;
fail:
    {
        xerror* cause = xrtTakeError();
        xrtBufferUnit(&wire);
        if (response) xrtHttp1ServerResponseDestroy(response);
        xrtHttpBodyDestroy(body);
        if (cause) xrtSetErrorTake(cause);
        return -1;
    }
}

int xl6XhttpServerWireBody(xhttpbody* body, bool close, bool tunnel, xhttp1serverresponse** output)
{
    uint64 size = xrtHttpBodyLength(body);
    *output = NULL;
    if (!size || size == XHTTP_BODY_UNKNOWN) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *output = xrtHttpBridgeServerWireBody(body, size, close, tunnel);
    return *output ? 0 : -1;
}

int xl6XhttpServerWireChunks(xhttpbodychunk* const* slots, size_t count, bool close, bool tunnel,
    xhttp1serverresponse** output)
{
    *output = NULL;
    if (!count || count > SIZE_MAX / sizeof(xhttpbodychunk)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    xhttpbodychunk local[4];
    xhttpbodychunk* chunks = count <= 4 ? local : xrtMalloc(count * sizeof(*chunks));
    if (!chunks) return -1;
    uint64 total = 0;
    size_t used = 0;
    /* Consume each slot provisionally. Repeated slots are now empty. Restore
     * the moved prefix on every failure before handing leases to XRT. */
    for (; used < count; ++used) {
        xhttpbodychunk* slot = slots[used];
        if (!slot || !slot->Data || !slot->Release || !slot->Size || slot->Size >= UINT64_MAX - total) {
            xrtSetErrorKind(XERR_ARGUMENT);
            goto restore;
        }
        total += slot->Size;
        chunks[used] = *slot;
        *slot = (xhttpbodychunk){0};
    }
    *output = xrtHttpBridgeServerWireChunks(chunks, count, total, close, tunnel);
    if (!*output) goto restore;
    xrtHttpBridge1ServerResponseOwnRefs(*output);
    if (chunks != local) xrtFree(chunks);
    return 0;
restore:
    for (size_t i = 0; i < used; ++i) *slots[i] = chunks[i];
    if (chunks != local) xrtFree(chunks);
    return -1;
}
