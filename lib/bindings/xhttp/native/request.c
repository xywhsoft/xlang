#include <string.h>
#include "xlang_xhttp_request.h"

static bool destroyRequest(void* raw)
{
    xrtHttpRequestDestroy(raw);
    return true;
}

static bool beginRequest(void* raw, void* storage)
{
    XL6XhttpRequestCall* call = storage;
    call->Request = raw;
    return true;
}

static bool endRequest(void* storage)
{
    XL6XhttpRequestCall* call = storage;
    call->Request = NULL;
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpRequestPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.request",
    .watchAlignment = 1,
    .callBytes = sizeof(XL6XhttpRequestCall),
    .callAlignment = _Alignof(XL6XhttpRequestCall),
    .CallBegin = beginRequest,
    .CallEnd = endRequest,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY,
    .Destroy = destroyRequest
};

/* Header and trailer containers keep their addresses until request destruction.
 * The owner retires all dependent views before it releases either container. */
static bool watchRequestFields(void* raw, void* storage, void (*invalidate)(void*), void* user)
{
    (void)invalidate;
    (void)user;
    XL6XhttpRequestFieldWatch* watch = storage;
    watch->Fields = raw;
    return true;
}

static void unwatchRequestFields(void* storage)
{
    XL6XhttpRequestFieldWatch* watch = storage;
    watch->Fields = NULL;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpRequestFieldsPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.request.fields",
    .watchBytes = sizeof(XL6XhttpRequestFieldWatch),
    .watchAlignment = _Alignof(XL6XhttpRequestFieldWatch),
    .Watch = watchRequestFields,
    .Unwatch = unwatchRequestFields,
    .callAlignment = 1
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
