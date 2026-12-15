#include "xlang_xrudp_stream.h"

static bool dropReceive(void* raw)
{
    xrtRudpReceiveDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpReceivePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.receive",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropReceive
};

static bool dropTransmit(void* raw)
{
    xrtRudpTransmitDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpTransmitPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.transmit",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropTransmit
};

static bool dropMessage(void* raw)
{
    xrtRudpMessageDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpMessagePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.message",
    .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropMessage
};
