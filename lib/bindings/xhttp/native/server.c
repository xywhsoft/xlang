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

SERVER_POLICY(xl6XhttpServerRequestPolicy, "server.request", destroyRequest);
SERVER_POLICY(xl6XhttpServerExchangePolicy, "server.exchange", destroyExchange);
SERVER_POLICY(xl6XhttpServerResponsePolicy, "server.response", destroyResponse);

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
