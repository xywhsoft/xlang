#include "xl6_codec_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CodecPercentBytesSpanV1(xbytesview value,int64_t size,xstrview safe,bool form,bool unreserved,int64_t safeSize)
{xbytesview input;return xl6BufferSpanInput(value,size,&input)?xl6CodecPercentViewV1(input,safe,form,unreserved,safeSize):xl6TextFailure;}
