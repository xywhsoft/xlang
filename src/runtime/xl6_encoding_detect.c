#include "src/runtime/xl6_encoding_detect_internal.h"

XL6_ProductI64x3V1 xl6EncodingGuessTextV1(xstrview text, int64_t size)
{ return xl6TextSelectRaw(&text,size) ? xl6EncodingGuess(text) : (XL6_ProductI64x3V1){0,0,0}; }
/* Synchronous input spans; no preliminary managed bytes allocation. */
XL6_ProductI64x3V1 xl6EncodingGuessBytesSpanV1(xbytesview data, int64_t size)
{
    xstrview view;
    return xl6UnicodeSpan(data,size,&view) ? xl6EncodingGuess(view) : (XL6_ProductI64x3V1){0,0,0};
}
