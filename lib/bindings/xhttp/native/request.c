#include "xlang_xhttp_request.h"

static bool destroyRequest(void* raw)
{
    xrtHttpRequestDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.request",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyRequest
};
