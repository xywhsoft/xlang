#include "xlang_xrudp_address.h"

static bool dropDiscovery(void* raw)
{
    xrtSecureZero(raw, sizeof(xrudpdiscovery));
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpDiscoveryPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.discovery",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropDiscovery, .DestroyUnadopted = dropDiscovery
};

static bool dropPunch(void* raw)
{
    xrtSecureZero(raw, sizeof(xrudppunch));
    xrtFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpPunchPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.punch",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropPunch, .DestroyUnadopted = dropPunch
};
