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
