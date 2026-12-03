#include "src/runtime/xl6_encoding_internal.h"

static xvalue* xl6EncodingTake(unsigned char* data, size_t size)
{
    xvalue* result;
    if (!data) return NULL;
    if (size > INT64_MAX) { xrtFree(data); xrtSetErrorKind(XERR_RANGE); return NULL; }
    result = xrtValueBytesTake(&data, size);
    if (!result) xrtFree(data);
    return result;
}
xvalue* xl6EncodingEncodeV1(xstrview text, int64_t encoding, bool bom, int64_t policy, int64_t size)
{
    size_t output = 0;
    unsigned char* data;
    if (!xl6EncodingOptions(encoding, policy) || !xl6TextSelectRaw(&text, size)) return NULL;
    data = xrtTranscode((xbytesview){(const unsigned char*)text.Data, text.Size},
        XENCODING_UTF8, (xencoding)encoding, (xutfpolicy)policy, bom, &output);
    return xl6EncodingTake(data, output);
}
xstrview xl6EncodingDecodeV1(const xvalue* value, int64_t encoding, int64_t policy, int64_t bom, int64_t size)
{
    xstrview input;
    size_t output = 0;
    unsigned char* data;
    if (!xl6EncodingOptions(encoding, policy) || !xl6UnicodeBytes(value, size, &input) ||
        !xl6EncodingSource(&input, encoding, bom)) return xl6TextFailure;
    data = xrtTranscode((xbytesview){(const unsigned char*)input.Data, input.Size},
        (xencoding)encoding, XENCODING_UTF8, (xutfpolicy)policy, false, &output);
    return xl6TextOwn((char*)data, output);
}
xvalue* xl6EncodingTranscodeV1(const xvalue* value, int64_t source, int64_t target, int64_t policy, int64_t bom, int64_t size)
{
    xstrview input;
    size_t output = 0;
    unsigned char* data;
    if (!xl6EncodingOptions(source, policy) || !xl6EncodingOptions(target, policy)) return NULL;
    if (bom < 0 || bom > 7) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    if (!xl6UnicodeBytes(value, size, &input) || !xl6EncodingSource(&input, source, bom & 3)) return NULL;
    data = xrtTranscode((xbytesview){(const unsigned char*)input.Data, input.Size},
        (xencoding)source, (xencoding)target, (xutfpolicy)policy, (bom & 4) != 0, &output);
    return xl6EncodingTake(data, output);
}
int64_t xl6EncodingBomV1(const xvalue* value, int64_t size)
{
    xstrview input;
    return xl6UnicodeBytes(value, size, &input)
        ? (int64_t)xrtEncodingBom((xbytesview){(const unsigned char*)input.Data, input.Size}, NULL) : 0;
}
int64_t xl6EncodingBomSizeV1(const xvalue* value, int64_t size)
{
    xstrview input;
    size_t width = 0;
    if (xl6UnicodeBytes(value, size, &input))
        (void)xrtEncodingBom((xbytesview){(const unsigned char*)input.Data, input.Size}, &width);
    return (int64_t)width;
}
xvalue* xl6EncodingBomBytesV1(int64_t encoding)
{
    unsigned char data[4];
    size_t width;
    if (!xl6EncodingOptions(encoding, XUTF_STRICT)) return NULL;
    width = xrtEncodingWriteBom((xencoding)encoding, data, sizeof(data));
    return xrtValueBytes((xbytesview){data, width});
}

xvalue* xl6EncodingTranscodeSpanV1(xbytesview value, int64_t source, int64_t target, int64_t policy, int64_t bom, int64_t size)
{
    xstrview input;
    size_t output = 0;
    unsigned char* data;
    if (!xl6EncodingOptions(source, policy) || !xl6EncodingOptions(target, policy)) return NULL;
    if (bom < 0 || bom > 7) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    if (!xl6UnicodeSpan(value, size, &input) || !xl6EncodingSource(&input, source, bom & 3)) return NULL;
    data = xrtTranscode((xbytesview){(const unsigned char*)input.Data, input.Size},
        (xencoding)source, (xencoding)target, (xutfpolicy)policy, (bom & 4) != 0, &output);
    return xl6EncodingTake(data, output);
}
