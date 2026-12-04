#ifndef XL6_COMPRESS_INTERNAL_H
#define XL6_COMPRESS_INTERNAL_H
#include "xl6_codec_internal.h"
#include "xl6_text_thread.h"
#include "xl6_compress_raw.h"

static inline bool xl6CompressOutput(xbytesview data,ptr target)
{
    xbuffer* buffer=target;
    if (data.Size>(size_t)INT64_MAX-buffer->Size) {xrtSetErrorKind(XERR_RANGE);return false;}
    bool ok=xrtBufferAppend(buffer,data);
    if (!ok && !xrtGetError()) xrtSetErrorKind(XERR_MEMORY);
    return ok;
}
/* Native consumers must not invalidate a borrowed input by appending into the
 * same allocation. Check address arithmetic before touching the stream. */
static inline bool xl6CompressOutputTarget(void* raw,xbytesview input,xbuffer** output)
{
    *output=xl6BufferChecked(raw);if (!*output) return false;
    uintptr_t a=(uintptr_t)input.Data,b=(uintptr_t)(*output)->Data;
    size_t capacity=(*output)->Capacity;
    if ((input.Size && (!a || input.Size>UINTPTR_MAX-a)) || (capacity && (!b || capacity>UINTPTR_MAX-b)) ||
        (input.Size && capacity && a<b+capacity && b<a+input.Size)) {
        xrtSetErrorKind(XERR_ARGUMENT);return false;
    }
    return true;
}
#endif
