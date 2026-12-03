#include "src/runtime/xl6_encoding_internal.h"

xstrview xl6EncodingRepairTextV1(xstrview text, int64_t size)
{
    size_t output = 0;
    unsigned char* data;
    if (!xl6TextSelectRaw(&text, size)) return xl6TextFailure;
    data = xrtTranscode((xbytesview){(const unsigned char*)text.Data, text.Size},
        XENCODING_UTF8, XENCODING_UTF8, XUTF_REPLACE, false, &output);
    return xl6TextOwn((char*)data, output);
}

xstrview xl6EncodingDecodeSpanV1(xbytesview value, int64_t encoding, int64_t policy, int64_t bom, int64_t size)
{
    xstrview input;
    size_t output = 0;
    unsigned char* data;
    if (!xl6EncodingOptions(encoding, policy) || !xl6UnicodeSpan(value, size, &input) ||
        !xl6EncodingSource(&input, encoding, bom)) return xl6TextFailure;
    data = xrtTranscode((xbytesview){(const unsigned char*)input.Data, input.Size},
        (xencoding)encoding, XENCODING_UTF8, (xutfpolicy)policy, false, &output);
    return xl6TextOwn((char*)data, output);
}

int64_t xl6EncodingBomSpanV1(xbytesview value, int64_t size)
{
    xstrview input;
    return xl6UnicodeSpan(value, size, &input)
        ? (int64_t)xrtEncodingBom((xbytesview){(const unsigned char*)input.Data, input.Size}, NULL) : 0;
}

int64_t xl6EncodingBomSizeSpanV1(xbytesview value, int64_t size)
{
    xstrview input;
    size_t width = 0;
    if (xl6UnicodeSpan(value, size, &input))
        (void)xrtEncodingBom((xbytesview){(const unsigned char*)input.Data, input.Size}, &width);
    return (int64_t)width;
}
