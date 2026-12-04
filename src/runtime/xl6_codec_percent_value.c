#include "xl6_codec_internal.h"

xstrview xl6CodecPercentBytesV1(const xvalue* value,int64_t size,xstrview safe,bool form,bool unreserved,int64_t safeSize)
{xbytesview input;return xl6BufferBytesInput(value,size,&input)?xl6CodecPercentViewV1(input,safe,form,unreserved,safeSize):xl6TextFailure;}
xvalue* xl6CodecPercentDecodeV1(xstrview text,int64_t size,bool form)
{
    size_t length = 0;
    bytes data = xl6CodecPercentDecodeRaw(text, size, form, &length);
    return xl6CodecBytesTake(data, length);
}
