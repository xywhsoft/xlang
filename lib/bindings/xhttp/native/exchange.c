#include <string.h>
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

static bool copyResponseFields(xhttpresponse* response, const xhttpheaders* fields, bool trailers)
{
    const xhttpfield* data = xrtHttpHeadersData(fields);
    size_t count = xrtHttpHeadersCount(fields);
    for (size_t i = 0; i < count; ++i) {
        bool ok = trailers ? xrtHttpBridgeResponseAddTrailer(response, NULL, data[i].Name, data[i].Value)
                           : xrtHttpBridgeResponseAddHeader(response, data[i].Name, data[i].Value);
        if (!ok) {
            xrtHttpBridgeResponseWrapError(XERR_VALUE, XHTTP_RESPONSE_ERROR_HEADER,
                "snapshot-http-response", "failed to copy response fields");
            return false;
        }
    }
    return true;
}

/* A transaction adapter receives bytes or an already delivered length. Publish
 * the response only after all of its independent storage has been acquired. */
static int snapshotResponse(const XL6XhttpResponseInfo* info, const xhttpheaders* headers,
    const xhttpheaders* trailers, const xbytesview* data, uint64 delivered, xstrview url, xstrview reason,
    uint64 wire, xstrview encoding, xhttpresponse** output)
{
    *output = NULL;
    xurl parsed;
    if ((url.Size && !xrtHttpBridgeUrlParseValue(url, &parsed)) ||
        (encoding.Size && (!xrtHttpTokenValid(encoding) || encoding.Size == SIZE_MAX ||
                           wire == XHTTP_BODY_UNKNOWN))) {
        xrtHttpBridgeResponseSetError(XERR_ARGUMENT, XHTTP_RESPONSE_ERROR_ARGUMENT,
            "snapshot-http-response", "invalid URL, encoding or missing encoded length", NULL);
        return -1;
    }
    xhttpresponse* response = xrtHttpBridgeResponseCreate((xhttpversion)info->Version, info->Status, reason, NULL);
    if (!response) return -1;
    if (!copyResponseFields(response, headers, false) || !copyResponseFields(response, trailers, true) ||
        (url.Size && !xrtHttpBridgeResponseSetUrl(response, url)))
        goto fail;
    xrtHttpBridgeResponseSetRedirects(response, info->Redirects);
    xrtHttpBridgeResponseSetFlags(response, XHTTP_RESPONSE_STREAMED);
    if (!xrtHttpBridgeResponseAddWireBody(response, wire == XHTTP_BODY_UNKNOWN ? delivered : wire))
        goto fail;
    if (data) {
        if (data->Size && !xrtHttpBridgeResponseBufferDeliveredBody(response, *data))
            goto fail;
        xrtHttpBridgeResponseSetBodyBytes(response, delivered);
        xrtHttpBridgeResponseSetBuffered(response);
    } else if (!xrtHttpBridgeResponseDeliverBody(response, delivered)) {
        goto fail;
    }
    if (encoding.Size) {
        char* name = xrtMalloc(encoding.Size + 1);
        if (!name) goto fail;
        memcpy(name, encoding.Data, encoding.Size);
        name[encoding.Size] = 0;
        xrtHttpBridgeResponseSetDecoded(response, name, encoding.Size);
    }
    *output = response;
    return 0;
fail:
    {
        xerror* failure = xrtTakeError();
        xrtHttpResponseDestroy(response);
        if (failure) xrtSetErrorTake(failure);
    }
    return -1;
}

int xl6XhttpBufferedResponse(const XL6XhttpResponseInfo* info, const xhttpheaders* headers,
    const xhttpheaders* trailers, xbytesview body, xstrview url, xstrview reason, uint64 wire,
    xstrview encoding, xhttpresponse** output)
{
    return snapshotResponse(info, headers, trailers, &body, (uint64)body.Size, url, reason, wire, encoding, output);
}

int xl6XhttpDeliveredResponse(const XL6XhttpResponseInfo* info, const xhttpheaders* headers,
    const xhttpheaders* trailers, uint64 delivered, xstrview url, xstrview reason, uint64 wire,
    xstrview encoding, xhttpresponse** output)
{
    return snapshotResponse(info, headers, trailers, NULL, delivered, url, reason, wire, encoding, output);
}

int xl6XhttpResponseValueInto(const xhttpresponse* response, size_t index,
    void* output, size_t capacity, size_t* size)
{
    *size = 0;
    if (!xrtHttpBridgeResponseOutputValid(response, output, capacity)) {
        xrtHttpBridgeResponseSetError(XERR_ARGUMENT, XHTTP_RESPONSE_ERROR_ARGUMENT,
            "read-http-response-value", "invalid response output", NULL);
        return -1;
    }
    const xhttpfield* field = xrtHttpResponseHeaderAt(response, index);
    if (!field) return -1;
    *size = field->Value.Size;
    if (output && capacity < *size) return 0;
    if (output && *size) memcpy(output, field->Value.Data, *size);
    return 1;
}
