#include "xl6_codec_internal.h"

xstrview xl6CodecBase64BytesV1(const xvalue* value,int64_t size,int64_t flags,xstrview alphabet,int64_t alphabetSize)
{xbytesview input;return xl6BufferBytesInput(value,size,&input)?xl6CodecBase64ViewV1(input,flags,alphabet,alphabetSize):xl6TextFailure;}
xvalue* xl6CodecBase64DecodeV1(xstrview text,int64_t size,int64_t flags,xstrview alphabet,int64_t alphabetSize)
{
    size_t length = 0;
    bytes data = xl6CodecBase64DecodeRaw(text, size, flags, alphabet, alphabetSize, &length);
    return xl6CodecBytesTake(data, length);
}
