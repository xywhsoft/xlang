#include "xlang_xhttp_request_plan.h"

static bool destroyRequestPlan(void* raw)
{
    xrtHttp1RequestPlanDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpRequestPlanPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.request-plan",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyRequestPlan
};
