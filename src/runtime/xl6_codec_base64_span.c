#include "xl6_codec_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
xstrview xl6CodecBase64BytesSpanV1(xbytesview value,int64_t size,int64_t flags,xstrview alphabet,int64_t alphabetSize)
{xbytesview input;return xl6BufferSpanInput(value,size,&input)?xl6CodecBase64ViewV1(input,flags,alphabet,alphabetSize):xl6TextFailure;}
