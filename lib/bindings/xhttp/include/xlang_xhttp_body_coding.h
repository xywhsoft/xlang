#ifndef XLANG_XHTTP_BODY_CODING_H
#define XLANG_XHTTP_BODY_CODING_H

#include "xlang_xhttp_body.h"

typedef struct XL6XhttpBodyDecodeResult {
    xhttpbody* Body;
    int Status;
} XL6XhttpBodyDecodeResult;

extern const XL6_ForeignViewDescriptorV1 xl6XhttpBodyDecodeResultPolicy;

static inline int xl6XhttpBodyDeflate(xhttpbody* source, const xhttpbodydeflateconfig* config, xhttpbody** output)
{
    *output = xrtHttpBodyDeflate(source, config);
    return *output ? 0 : -1;
}

static inline int xl6XhttpBodyInflate(xhttpbody* source, const xhttpbodyinflateconfig* config, xhttpbody** output)
{
    *output = xrtHttpBodyInflate(source, config);
    return *output ? 0 : -1;
}

int xl6XhttpBodyDecode(xhttpbody*, xbytesview, const xhttpbodydecodeconfig*, XL6XhttpBodyDecodeResult**);
int xl6XhttpBodyDecodeHeaders(xhttpbody*, const xhttpheaders*, const xhttpbodydecodeconfig*, XL6XhttpBodyDecodeResult**);
int xl6XhttpBodyDecodeRetain(const XL6XhttpBodyDecodeResult*, xhttpbody**);
void xl6XhttpBodyDecodeDrop(XL6XhttpBodyDecodeResult*);

#endif
