#include "xlang_xhttp_exchange.h"

static bool destroyExchange(void* raw)
{
    xrtHttp1ExchangeDestroy(raw);
    return true;
}

static bool destroyResponse(void* raw)
{
    xrtHttpResponseDestroy(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpExchangePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.exchange",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyExchange
};

const XL6_ForeignViewDescriptorV1 xl6XhttpResponsePolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.response",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyResponse
};

static int openPrepared(xhttp1requestplan* plan, const xhttp1exchangeconfig* config, xhttp1exchange** output)
{
    *output = NULL;
    if (!plan) return -1;
    *output = xrtHttp1ExchangeCreate(plan, config, NULL);
    if (*output) return 0;
    xerror* failure = xrtTakeError();
    xrtHttp1RequestPlanDestroy(plan);
    xrtSetErrorTake(failure);
    return -1;
}

int xl6XhttpExchangeOpen(const xhttprequest* request, const xhttp1exchangeconfig* config, xhttp1exchange** output)
{
    return openPrepared(xrtHttp1RequestPrepare(request, NULL), config, output);
}

int xl6XhttpExchangeOpenForm(const xhttprequest* request, xhttp1targetform form,
    const xhttp1exchangeconfig* config, xhttp1exchange** output)
{
    xhttp1requestplan* plan = NULL;
    xl6XhttpRequestPrepareForm(request, form, &plan);
    return openPrepared(plan, config, output);
}

int xl6XhttpExchangeOpenTarget(const xhttprequest* request, xhttp1targetform form, xbytesview target,
    const xhttp1exchangeconfig* config, xhttp1exchange** output)
{
    xhttp1requestplan* plan = NULL;
    xl6XhttpRequestPrepareTarget(request, form, target, &plan);
    return openPrepared(plan, config, output);
}
