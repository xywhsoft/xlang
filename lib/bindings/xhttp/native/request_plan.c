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

/* The field is read synchronously while the request target and plan are
 * prepared. The caller can release both input strings after this call. */
static bool planField(xstrview method, xstrview target, void* context, xhttpfield* output)
{
    (void)method;
    (void)target;
    *output = *(const xhttpfield*)context;
    return true;
}

int xl6XhttpRequestPlanWithField(const xhttprequest* request, xbytesview name, xbytesview value,
    xhttp1targetform form, xbytesview target, xhttp1requestplan** output)
{
    xhttpfield field = {xl6XhttpBytesAsTextView(name), xl6XhttpBytesAsTextView(value)};
    xhttp1requestoptions options;
    xrtHttp1RequestOptionsInit(&options);
    options.TargetForm = form;
    if (target.Size || form == XHTTP1_TARGET_CUSTOM) {
        options.CustomTarget = xl6XhttpBytesAsTextView(target);
        if (!options.CustomTarget.Data) options.CustomTarget.Data = "";
    }
    *output = xrtHttpBridge1RequestPrepareField(request, &options, planField, &field);
    return *output ? 0 : -1;
}
