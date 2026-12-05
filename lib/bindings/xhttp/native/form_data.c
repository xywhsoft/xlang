#include "xlang_xhttp_form_data.h"

static bool destroyFormData(void* raw)
{
    xrtFormDataDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpFormDataPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.formdata", .watchAlignment = 1, .callAlignment = 1, .Destroy = destroyFormData
};
