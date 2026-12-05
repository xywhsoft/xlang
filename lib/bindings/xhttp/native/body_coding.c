#include "xlang_xhttp_body_coding.h"
#include "xlang_xhttp_query.h"

static int adoptDecodedBody(xhttpbodydecoderesult status, xhttpbody* body, XL6XhttpBodyDecodeResult** output)
{
    *output = NULL;
    if (status == XHTTP_BODY_DECODE_ERROR) return -1;
    XL6XhttpBodyDecodeResult* result = xrtMalloc(sizeof(*result));
    if (!result) {
        xrtHttpBodyDestroy(body);
        return -1;
    }
    *result = (XL6XhttpBodyDecodeResult){body, status};
    *output = result;
    return 0;
}

int xl6XhttpBodyDecode(xhttpbody* source, xbytesview encoding, const xhttpbodydecodeconfig* config,
    XL6XhttpBodyDecodeResult** output)
{
    xhttpbody* body = NULL;
    xhttpbodydecoderesult status = xrtHttpBodyDecode(source, xl6XhttpBytesAsTextView(encoding), config, &body);
    return adoptDecodedBody(status, body, output);
}

int xl6XhttpBodyDecodeHeaders(xhttpbody* source, const xhttpheaders* headers, const xhttpbodydecodeconfig* config,
    XL6XhttpBodyDecodeResult** output)
{
    xhttpbody* body = NULL;
    xhttpbodydecoderesult status = xrtHttpBodyDecodeFields(source,
        xrtHttpHeadersData(headers), xrtHttpHeadersCount(headers), config, &body);
    return adoptDecodedBody(status, body, output);
}

int xl6XhttpBodyDecodeRetain(const XL6XhttpBodyDecodeResult* result, xhttpbody** output)
{
    return xl6XhttpBodyRetain(result->Body, output);
}

void xl6XhttpBodyDecodeDrop(XL6XhttpBodyDecodeResult* result)
{
    if (!result) return;
    xrtHttpBodyDestroy(result->Body);
    xrtFree(result);
}

static bool destroyDecodeResult(void* raw)
{
    xl6XhttpBodyDecodeDrop(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6XhttpBodyDecodeResultPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xhttp.body.decode",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = destroyDecodeResult
};
