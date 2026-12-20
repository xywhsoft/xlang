#include <string.h>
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

int xl6XhttpRequestValueInto(const xhttprequest* request, size_t index,
    void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!xrtHttpBridgeRequestOutputValid(request, output, capacity)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return -1;
    }
    const xhttpfield* field = xrtHttpRequestHeaderAt(request, index);
    if (!field) return -1;
    *size = field->Value.Size;
    if (output && capacity < *size) return 0;
    if (output && *size) memcpy(output, field->Value.Data, *size);
    return 1;
}
