#include "xlang_xrudp_handshake.h"

int xl6RudpHandshakeAllocate(XL6RudpTrust handler, void* user, const XL6RudpTrustOwner* callback,
                             XL6RudpHandshake** output)
{
    *output = NULL;
    if (handler && (!callback || !callback->Hold || !callback->Drop)) return XRUDP_ARGUMENT;
    XL6RudpHandshake* owner = xrtCalloc(1, sizeof(*owner));
    if (!owner) return XRUDP_NO_MEMORY;
    if (handler) {
        if (!callback->Hold(callback->reference.Data)) {
            xrtFree(owner);
            return XRUDP_NO_MEMORY;
        }
        owner->Trust = (XL6RudpTrustRegistration){handler, user, *callback, false};
    }
    *output = owner;
    return XRUDP_OK;
}

void xl6RudpHandshakeDrop(XL6RudpHandshake* owner)
{
    if (!owner) return;
    xrtRudpHandshakeDestroy(owner->Native);
    if (owner->Trust.Handler) (void)owner->Trust.Owner.Drop(owner->Trust.Owner.reference.Data);
    xrtFree(owner);
}

static bool dropHandshake(void* raw)
{
    xl6RudpHandshakeDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpHandshakePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.handshake", .watchAlignment = 1,
    .callBytes = sizeof(XL6RudpNoiseScope), .callAlignment = _Alignof(XL6RudpNoiseScope),
    .CallBegin = xl6RudpBeginCall, .CallEnd = xl6RudpEndCall, .RequestClose = xl6RudpAllowCall,
    .TraceRaw = xl6RudpTraceTrust, .Destroy = dropHandshake,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY
};
