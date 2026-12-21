#include "xlang_xws_server.h"
#include <__xl_runtime/xl_foreign_error.h>

static bool destroyUpgradeFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

// The request Worker must return before Upgrade can finish. A waiting thread
// owns the result it obtains from the synchronized native Future.
const XL6_ForeignViewDescriptorV1 xl6XwsUpgradeFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-server.future", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyUpgradeFuture, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

static bool destroyUpgradeResult(void* raw)
{
    xrtWsServerResultDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XwsUpgradeResultPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws-server.result", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyUpgradeResult
};

/* Several result handles can refer to one slot. The native borrow must not
 * overlap Take. Pin just the connection and never call user code under lock. */
static xspinlock upgradeSlot = XRT_SPIN_INIT;

int xl6XwsUpgradeRead(const xwsserverresult* result, XL6XwsUpgradeInfo* output)
{
    if (!xrtSpinLock(&upgradeSlot)) return -1;
    const xwsconn* connection = xrtWsServerResultConnection(result);
    *output = (XL6XwsUpgradeInfo){connection != NULL,
        connection ? xrtWsConnState(connection) : XWS_CONN_CLOSED,
        connection ? xrtWsConnRole(connection) : XWS_ROLE_SERVER};
    (void)xrtSpinUnlock(&upgradeSlot);
    return 0;
}

bool xl6XwsUpgradeHasConnection(const xwsserverresult* result)
{
    if (!xrtSpinLock(&upgradeSlot)) return false;
    bool present = xrtWsServerResultConnection(result) != NULL;
    (void)xrtSpinUnlock(&upgradeSlot);
    return present;
}

bool xl6XwsUpgradeWithConnection(const xwsserverresult* result, XL6XwsInspectConnection inspect, ptr data)
{
    if (!xrtSpinLock(&upgradeSlot)) return false;
    xwsconn* connection = xrtWsServerResultConnection(result);
    xwsconn* held = connection ? xrtWsConnRef(connection) : NULL;
    (void)xrtSpinUnlock(&upgradeSlot);
    if (connection && !held) return false;
    inspect(data, held);
    if (held) xrtWsConnDestroy(held);
    return true;
}

int xl6XwsUpgradeTakeConnection(xwsserverresult* result, xwsconn** output)
{
    *output = NULL;
    if (!xrtSpinLock(&upgradeSlot)) return -1;
    *output = xrtWsServerResultTakeConnection(result);
    (void)xrtSpinUnlock(&upgradeSlot);
    return 0;
}

bool xl6XwsServerSelectDeflate(const xwsdeflate* offer, xwsdeflate* response, ptr data)
{
    const XL6XwsDeflatePolicy* policy = data;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) {
        if (!xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
        return false;
    }
    bool accepted = policy->select(policy->data, offer, response);
    xl6_error_result outcome = xl6ErrorScopeEnd(&scope);
    if (outcome.ok) return accepted;
    // XRT distinguishes a false result with a diagnostic from a voluntary decline.
    if (outcome.error) xrtSetErrorTake(outcome.error);
    else xrtSetErrorKind(XERR_MEMORY);
    return false;
}

bool xl6XwsServerCheck(const xhttpserverrequest* request, const XL6XwsServerConfig* config,
    xstrview protocols, XL6XwsInspectHandshake inspect, ptr context,
    XL6XwsInspectHandshakeError inspectError, ptr errorContext, XL6XwsSelectDeflate select, ptr deflateData)
{
    xwsserverconfig native = xl6XwsServerNativeConfig(config, protocols);
    XL6XwsDeflatePolicy policy = {select, deflateData};
    xl6XwsServerSetDeflatePolicy(&native, &policy);
    xwsserverhandshake handshake;
    if (xrtWsServerCheck(request, &native, &handshake)) {
        inspect(context, &handshake);
        return true;
    }
    if (!inspectError) return false;
    xerror* error = xrtTakeError();
    inspectError(errorContext, error);
    xrtErrorFree(error);
    return true;
}

bool xl6XwsServerWithHeaders(XL6XwsEditHeaders edit, ptr data)
{
    xhttpheaders* headers = xrtHttpHeadersCreate(NULL);
    if (!headers) return false;
    edit(data, headers);
    xrtHttpHeadersDestroy(headers);
    return true;
}

bool xl6XwsServerWithReply(const xwsserverhandshake* handshake, XL6XwsInspectReply inspect, ptr data)
{
    xhttpreply* reply = xrtWsServerReply(handshake);
    if (!reply) return false;
    inspect(data, reply);
    xrtHttpReplyDestroy(reply);
    return true;
}
