#include "xlang_xrudp_datagram.h"

static bool dropDatagrams(void* raw)
{
    xrtRudpDatagramDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpDatagramPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.datagrams",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropDatagrams
};
