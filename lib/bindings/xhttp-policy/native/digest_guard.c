#include "xlang_xhttp_digest_guard.h"

static bool destroyReplay(void* raw)
{
    xrtHttpDigestReplayDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpReplayPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp-policy.digest-replay", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = destroyReplay
};
