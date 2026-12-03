#include "src/runtime/xl6_encoding_detect_internal.h"

XL6_ProductI64x3V1 xl6EncodingGuessBytesV1(const xvalue* data, int64_t size)
{
    xstrview view;
    return xl6UnicodeBytes(data,size,&view) ? xl6EncodingGuess(view) : (XL6_ProductI64x3V1){0,0,0};
}
