#ifndef XL6_NUMBER_FORMAT_INTERNAL_H
#define XL6_NUMBER_FORMAT_INTERNAL_H

#include "src/runtime/xl6_text_internal.h"

/* Format into one independent allocation before mutating the buffer. This
 * makes aliasing inputs safe and keeps the logical bytes unchanged on either
 * formatting or growth failure. No intermediate xvalue/string conversion. */
static inline bool xl6NumberAppend(xbuffer* buffer, xstrview text)
{
    if (!text.Data) return false;
    bool ok = xrtBufferAppend(buffer, (xbytesview){(const uint8*)text.Data, text.Size});
    xrtFree((void*)text.Data);
    return ok;
}
#endif
