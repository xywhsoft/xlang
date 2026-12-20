#ifndef XLANG_XHTTP_REQUEST_PLAN_H
#define XLANG_XHTTP_REQUEST_PLAN_H

#include "xlang_xhttp_request.h"

extern const XL6_ForeignViewDescriptorV1 xl6XhttpRequestPlanPolicy;

static inline xhttp1targetform xl6XhttpRequestDefaultTargetForm(void)
{
    xhttp1requestoptions options;
    xrtHttp1RequestOptionsInit(&options);
    return options.TargetForm;
}

static inline int xl6XhttpRequestPrepare(const xhttprequest* request, xhttp1requestplan** output)
{
    *output = xrtHttp1RequestPrepare(request, NULL);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRequestPrepareOptions(const xhttprequest* request, xhttp1targetform form,
    xstrview target, xhttp1requestplan** output)
{
    xhttp1requestoptions options;
    xrtHttp1RequestOptionsInit(&options);
    options.TargetForm = form;
    options.CustomTarget = target;
    *output = xrtHttp1RequestPrepare(request, &options);
    return *output ? 0 : -1;
}

static inline int xl6XhttpRequestPrepareForm(const xhttprequest* request, xhttp1targetform form, xhttp1requestplan** output)
{
    return xl6XhttpRequestPrepareOptions(request, form, (xstrview){0}, output);
}

static inline int xl6XhttpRequestPrepareTarget(const xhttprequest* request, xhttp1targetform form,
    xbytesview target, xhttp1requestplan** output)
{
    xstrview text = xl6XhttpBytesAsTextView(target);
    if (!text.Data && !text.Size) text.Data = "";
    return xl6XhttpRequestPrepareOptions(request, form, text, output);
}

static inline int xl6XhttpRequestPlanRetainBody(const xhttp1requestplan* plan, xhttpbody** output)
{
    xhttpbody* body = xrtHttp1RequestPlanBody(plan);
    *output = NULL;
    return body ? xl6XhttpBodyRetain(body, output) : 0;
}

static inline xbytesview xl6XhttpRequestPlanTarget(const xhttp1requestplan* plan)
{
    xstrview target = xrtHttp1RequestPlanTarget(plan);
    return (xbytesview){(const uint8*)target.Data, target.Size};
}

int xl6XhttpRequestPlanWithField(const xhttprequest*, xbytesview, xbytesview,
    xhttp1targetform, xbytesview, xhttp1requestplan**);

#endif
