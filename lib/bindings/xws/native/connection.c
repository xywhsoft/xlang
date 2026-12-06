#include "xlang_xws_connection.h"

static bool destroyConnection(void* raw)
{
    xrtWsConnDestroy(raw);
    return true;
}

static bool destroyFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

void xl6XwsDropUnpublished(xwsconn* connection)
{
    if (!connection) return;
    xerror* primary = xrtTakeError();
    (void)xrtWsConnAbort(connection);
    xrtWsConnDestroy(connection);
    xrtSetErrorTake(primary);
}

const XL6_ForeignViewDescriptorV1 xl6XwsConnectionPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.connection", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyConnection
};

const XL6_ForeignViewDescriptorV1 xl6XwsFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xws.future", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFuture
};
