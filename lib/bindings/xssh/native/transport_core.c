#include "xlang_xssh_transport_core.h"

int xl6SshTransportCoreCreate(uint32 role, double timer, const xsshrekeypolicy* policy,
                             uint32 limit, XL6SshTransportCore** output)
{
    *output = NULL;
    XL6SshTransportCore* core = xrtCalloc(1, sizeof(*core));
    if (!core) return -1;
    if (!xrtSshTransportCoreInit(&core->value, (xsshrole)role, limit, policy, timer)) {
        xrtFree(core);
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    *output = core;
    return 0;
}

int xl6SshTransportCoreDefault(uint32 role, double timer, uint32 limit, XL6SshTransportCore** output)
{
    return xl6SshTransportCoreCreate(role, timer, NULL, limit, output);
}

void xl6SshTransportCoreDrop(XL6SshTransportCore* core)
{
    if (!core) return;
    xrtSshTransportCoreClear(&core->value);
    xrtFree(core);
}

static bool destroyTransportCore(void* raw)
{
    xl6SshTransportCoreDrop(raw);
    return true;
}

static bool beginTransportCore(void* raw, void* scope)
{
    XL6SshTransportCore* core = raw;
    if (core->active) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    core->active = true;
    *(XL6SshTransportCore**)scope = core;
    return true;
}

static bool endTransportCore(void* scope)
{
    (*(XL6SshTransportCore**)scope)->active = false;
    return true;
}

static bool busyTransportCore(const void* raw)
{
    return ((const XL6SshTransportCore*)raw)->active;
}

/* Padding callbacks run synchronously. A nested call must never advance
 * sequence numbers or release the core being used by the outer call. */
const XL6_ForeignViewDescriptorV1 xl6SshTransportCorePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xssh.transport.core", .watchAlignment = 1,
    .callBytes = sizeof(XL6SshTransportScope), .callAlignment = _Alignof(XL6SshTransportScope),
    .CallBegin = beginTransportCore, .CallEnd = endTransportCore, .Busy = busyTransportCore,
    .Destroy = destroyTransportCore, .DestroyUnadopted = destroyTransportCore,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY | XL6_FOREIGN_VIEW_DESTROY_OWNS_NATIVE_SCOPE
};
