#include "xlang_xrudp_session.h"

static xrudpresult sendPacket(const void* data, size_t size, void* raw)
{
    XL6RudpSession* slot = raw;
    slot->InSend = true;
    int status = slot->Send(data, size, slot->User);
    slot->InSend = false;
    return (xrudpresult)status;
}

static xrudpresult sendPath(const void* data, size_t size, const xrudpaddress* destination, void* raw)
{
    XL6RudpSession* slot = raw;
    slot->InSend = true;
    int status = slot->PathSend(data, size, destination, slot->PathUser);
    slot->InSend = false;
    return (xrudpresult)status;
}

static bool allowSession(void* raw)
{
    if (!((XL6RudpSession*)raw)->InSend) return true;
    xrtSetErrorKind(XERR_STATE);
    return false;
}

static bool beginSession(void* raw, void* storage)
{
    (void)storage;
    return allowSession(raw);
}

static bool traceSession(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6RudpSession* slot = raw;
    return visit(slot->Owner.reference, context) &&
           (!slot->PathSend || visit(slot->PathOwner.reference, context));
}

void xl6RudpSessionDrop(XL6RudpSession* slot)
{
    if (!slot) return;
    xrtRudpSessionDestroy(slot->Native);
    if (slot->PathSend) (void)slot->PathOwner.Drop(slot->PathOwner.reference.Data);
    (void)slot->Owner.Drop(slot->Owner.reference.Data);
    xrtFree(slot);
}

static bool dropSession(void* raw)
{
    xl6RudpSessionDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpSessionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.session", .watchAlignment = 1,
    .callBytes = sizeof(XL6RudpNoiseScope), .callAlignment = _Alignof(XL6RudpNoiseScope),
    .CallBegin = beginSession, .CallEnd = xl6RudpEndCall, .RequestClose = allowSession,
    .TraceRaw = traceSession, .Destroy = dropSession,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY
};

/* Finish language ownership admission before any native transfer. A
 * failed open can retry with the original slot, callback and cipher. */
int xl6RudpSessionAllocate(XL6RudpSend send, void* user, const XL6RudpSendOwner* callback,
                           XL6RudpSession** output)
{
    *output = NULL;
    if (!send || !callback || !callback->Hold || !callback->Drop) return XRUDP_ARGUMENT;
    XL6RudpSession* slot = xrtCalloc(1, sizeof(*slot));
    if (!slot) return XRUDP_NO_MEMORY;
    if (!callback->Hold(callback->reference.Data)) {
        xrtFree(slot);
        return XRUDP_NO_MEMORY;
    }
    slot->Send = send;
    slot->User = user;
    slot->Owner = *callback;
    *output = slot;
    return XRUDP_OK;
}

unsigned int xl6RudpSessionCreate(XL6RudpSession* slot, const xrudpsessionconfig* config,
                                  XL6RudpCipher* cipher, uint64 now)
{
    if (slot->Native || !xl6RudpCipherLive(cipher)) return XRUDP_ARGUMENT;
    xrudpresult status = xrtRudpSessionCreate(config, cipher->Native, now, sendPacket, slot, &slot->Native);
    if (status == XRUDP_OK) cipher->Native = NULL;
    return status;
}

unsigned int xl6RudpSessionEnablePaths(XL6RudpSession* slot, const xrudpaddress* verified,
                                      XL6RudpPathSend send, void* user, const XL6RudpSendOwner* callback)
{
    if (!send || !callback || !callback->Hold || !callback->Drop) return XRUDP_ARGUMENT;
    if (!callback->Hold(callback->reference.Data)) return XRUDP_NO_MEMORY;
    xrudpresult status = xrtRudpSessionEnablePaths(slot->Native, verified, sendPath);
    if (status != XRUDP_OK) {
        (void)callback->Drop(callback->reference.Data);
        return status;
    }
    slot->PathSend = send;
    slot->PathUser = user;
    slot->PathOwner = *callback;
    return XRUDP_OK;
}
