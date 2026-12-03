#ifndef XL6_ENCODING_DETECT_INTERNAL_H
#define XL6_ENCODING_DETECT_INTERNAL_H

#include "src/runtime/xl6_unicode_internal.h"

static inline XL6_ProductI64x3V1 xl6EncodingGuess(xstrview view)
{
    xencodingguess guess = xrtEncodingGuess((xbytesview){(const unsigned char*)view.Data,view.Size});
    return (XL6_ProductI64x3V1){(int64_t)guess.Encoding,(int64_t)guess.BomSize,(int64_t)guess.Confidence};
}

#endif
