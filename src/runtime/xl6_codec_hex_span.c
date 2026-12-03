#include "xl6_codec_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CodecHexBytesSpanV1(xbytesview value,int64_t size,int64_t flags)
{xbytesview input;return xl6BufferSpanInput(value,size,&input)?xl6CodecHexViewV1(input,flags):xl6TextFailure;}
