#include "xlang_xrudp_future.h"

static bool dropFuture(void* raw)
{
    xrtFutureDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6RudpFuturePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xrudp.future", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = dropFuture, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};
