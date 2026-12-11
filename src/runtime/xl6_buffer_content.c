#include "src/runtime/xl6_buffer_internal.h"

void* xl6BufferFromTextV1(xstrview text, int64_t size)
{
    xbytesview view = {(const unsigned char*)text.Data, text.Size};
    return xl6BufferSelect(&view, size) ? xl6BufferCopyView(view) : NULL;
}
void* xl6BufferCopyV1(void* source, int64_t size)
{
    xbytesview view;
    return xl6BufferInput(source, size, &view) ? xl6BufferCopyView(view) : NULL;
}
bool xl6BufferResizeV1(void* raw, int64_t size, int64_t fill)
{
    xbuffer* buffer = xl6BufferChecked(raw);
    if (!buffer) return false;
    if (size < 0 || (uint64_t)size > SIZE_MAX || fill < 0 || fill > 255) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    size_t previous = buffer->Size;
    if (!xl6BufferAllocation(xrtBufferResize(buffer, (size_t)size))) return false;
    if ((size_t)size > previous && fill != 0)
        memset(buffer->Data + previous, (unsigned char)fill, (size_t)size - previous);
    return true;
}
bool xl6BufferTrimV1(void* raw)
{
    xbuffer* buffer = xl6BufferChecked(raw);
    return buffer && xl6BufferAllocation(xrtBufferTrim(buffer));
}

#define BUFFER_TEXT(Name, Operation) \
    bool Name(void* raw, xstrview text, int64_t size) { \
        xbytesview view = {(const unsigned char*)text.Data, text.Size}; \
        return xl6BufferSelect(&view, size) && xl6BufferApplyView(raw, view, Operation, 0); \
    }
#define BUFFER_BUFFER(Name, Operation) \
    bool Name(void* raw, void* source, int64_t size) { \
        xbytesview view; \
        return xl6BufferInput(source, size, &view) && xl6BufferApplyView(raw, view, Operation, 0); \
    }
BUFFER_TEXT(xl6BufferAssignTextV1, XL6_BUFFER_ASSIGN)
BUFFER_BUFFER(xl6BufferAssignBufferV1, XL6_BUFFER_ASSIGN)
BUFFER_TEXT(xl6BufferAppendTextV1, XL6_BUFFER_APPEND)
BUFFER_BUFFER(xl6BufferAppendBufferV1, XL6_BUFFER_APPEND)
#undef BUFFER_TEXT
#undef BUFFER_BUFFER
bool xl6BufferInsertTextV1(void* raw, int64_t offset, xstrview text, int64_t size)
{
    xbytesview view = {(const unsigned char*)text.Data, text.Size};
    return xl6BufferSelect(&view, size) && xl6BufferApplyView(raw, view, XL6_BUFFER_INSERT, offset);
}
bool xl6BufferInsertBufferV1(void* raw, int64_t offset, void* source, int64_t size)
{
    xbytesview view;
    return xl6BufferInput(source, size, &view) && xl6BufferApplyView(raw, view, XL6_BUFFER_INSERT, offset);
}
bool xl6BufferRemoveV1(void* raw, int64_t offset, int64_t count)
{
    xbuffer* buffer = xl6BufferChecked(raw);
    if (!buffer || !xl6BufferOffset(buffer, offset)) return false;
    size_t available = buffer->Size - (size_t)offset;
    if (count < -1 || (count >= 0 && (uint64_t)count > available)) {
        xrtSetErrorKind(XERR_RANGE);
        return false;
    }
    size_t removed = count < 0 ? available : (size_t)count;
    if (removed == 0) return true;
    return xrtBufferRemove(buffer, (size_t)offset, removed);
}

void* xl6BufferFromBytesSpanV1(xbytesview input,int64_t size)
{ return xl6BufferSelect(&input,size) ? xl6BufferCopyView(input) : NULL; }
bool xl6BufferAssignBytesSpanV1(void* raw,xbytesview input,int64_t size)
{ return xl6BufferSelect(&input,size) && xl6BufferApplyView(raw,input,XL6_BUFFER_ASSIGN,0); }
bool xl6BufferAppendBytesSpanV1(void* raw,xbytesview input,int64_t size)
{ return xl6BufferSelect(&input,size) && xl6BufferApplyView(raw,input,XL6_BUFFER_APPEND,0); }
bool xl6BufferInsertBytesSpanV1(void* raw,int64_t offset,xbytesview input,int64_t size)
{ return xl6BufferSelect(&input,size) && xl6BufferApplyView(raw,input,XL6_BUFFER_INSERT,offset); }
