#ifndef XL6_BUFFER_VIEW_H
#define XL6_BUFFER_VIEW_H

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
#endif
