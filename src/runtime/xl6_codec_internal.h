#ifndef XL6_CODEC_INTERNAL_H
#define XL6_CODEC_INTERNAL_H
#include "xl6_buffer_internal.h"
#include "xl6_codec_decode.h"
xstrview xl6CodecHexViewV1(xbytesview,int64_t);
xstrview xl6CodecBase64ViewV1(xbytesview,int64_t,xstrview,int64_t);
xstrview xl6CodecPercentViewV1(xbytesview,xstrview,bool,bool,int64_t);

/* Take owns the allocation on every path, including value allocation failure. */
static inline xvalue* xl6CodecBytesTake(bytes data,size_t size)
{
    if (!xl6CodecDecodedBufferValid(data, size)) return NULL;
    xvalue* result=xrtValueBytesTake(&data,size);
    xerror* error=xrtTakeError();xrtFree(data);xrtClearError();xrtSetErrorTake(error);
    return result;
}
#endif
