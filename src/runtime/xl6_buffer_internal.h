#ifndef XL6_BUFFER_INTERNAL_H
#define XL6_BUFFER_INTERNAL_H
#include "xl6_text_internal.h"
#include <stdlib.h>
#include <string.h>

/* Buffer remains the actual XRT byte resource. IO/hash/random adapters can
 * consume this native payload without a second layout or wrapper allocation.
 * This validates descriptors, not arbitrary pointers supplied through C FFI. */
static inline xbuffer* xl6BufferChecked(void* raw)
{
    xbuffer* buffer = raw;
    if (!buffer || buffer->Size > buffer->Capacity ||
        buffer->Capacity > INT64_MAX || (buffer->Capacity && !buffer->Data)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return NULL;
    }
    return buffer;
}
static inline bool xl6BufferSelect(xbytesview* view, int64_t size)
{
    if (size < -1) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (view->Size && !view->Data) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (size >= 0 && (uint64_t)size < view->Size) view->Size = (size_t)size;
    if (view->Size > INT64_MAX) { xrtSetErrorKind(XERR_RANGE); return false; }
    return true;
}
static inline bool xl6BufferAllocation(bool ok)
{
    if (!ok && xrtErrorKind(xrtGetError()) == XERR_NONE)
        xrtSetErrorKind(XERR_MEMORY);
    return ok;
}
/* Span and legacy readers share exactly the same prefix/error rules. */
static inline bool xl6BufferSpanInput(xbytesview input,int64_t size,xbytesview* output)
{ *output=input;return xl6BufferSelect(output,size); }
static inline bool xl6BufferBytesInput(const xvalue* value, int64_t size, xbytesview* view)
{
    if (!value || !xrtValueGetBytes(value, view)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    return xl6BufferSelect(view, size);
}
static inline bool xl6BufferInput(void* raw, int64_t size, xbytesview* view)
{
    xbuffer* buffer = xl6BufferChecked(raw);
    if (!buffer) return false;
    *view = xrtBufferView(buffer);
    return xl6BufferSelect(view, size);
}
static inline bool xl6BufferOffset(const xbuffer* buffer, int64_t offset)
{
    if (offset < 0 || (uint64_t)offset > buffer->Size) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    return true;
}

static inline void* xl6BufferCopyView(xbytesview view)
{
    xbuffer* result = xrtBufferFrom(view);
    xl6BufferAllocation(result != NULL);
    return result;
}
/* Input selection precedes XRT's transactional, self-alias-aware operations.
 * Append/insert accept raw byte prefixes of UTF-8 strings; only text output
 * validates that the selected bytes form complete UTF-8 scalars. */
typedef enum XL6_BufferOperation { XL6_BUFFER_ASSIGN, XL6_BUFFER_APPEND, XL6_BUFFER_INSERT } XL6_BufferOperation;
static inline bool xl6BufferApplyView(void* raw, xbytesview view, XL6_BufferOperation operation, int64_t offset)
{
    xbuffer* buffer = xl6BufferChecked(raw);
    if (!buffer) return false;
    if (operation == XL6_BUFFER_INSERT && !xl6BufferOffset(buffer, offset)) return false;
    if (operation != XL6_BUFFER_ASSIGN && view.Size > (size_t)INT64_MAX - buffer->Size) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    switch (operation) {
    case XL6_BUFFER_ASSIGN: return xl6BufferAllocation(xrtBufferAssign(buffer, view));
    case XL6_BUFFER_APPEND: return xl6BufferAllocation(xrtBufferAppend(buffer, view));
    case XL6_BUFFER_INSERT: return xl6BufferAllocation(xrtBufferInsert(buffer, (size_t)offset, view));
    }
    abort();
}
#endif
