#include "src/runtime/xl6_buffer_internal.h"

void* xl6BufferFromBytesV1(const xvalue* bytes, int64_t size)
{
    xbytesview view;
    return xl6BufferBytesInput(bytes, size, &view) ? xl6BufferCopyView(view) : NULL;
}

#define BUFFER_BYTES(Name, Operation) \
    bool Name(void* raw, const xvalue* bytes, int64_t size) { \
        xbytesview view; \
        return xl6BufferBytesInput(bytes, size, &view) && xl6BufferApplyView(raw, view, Operation, 0); \
    }
BUFFER_BYTES(xl6BufferAssignBytesV1, XL6_BUFFER_ASSIGN)
BUFFER_BYTES(xl6BufferAppendBytesV1, XL6_BUFFER_APPEND)
#undef BUFFER_BYTES

bool xl6BufferInsertBytesV1(void* raw, int64_t offset, const xvalue* bytes, int64_t size)
{
    xbytesview view;
    return xl6BufferBytesInput(bytes, size, &view) && xl6BufferApplyView(raw, view, XL6_BUFFER_INSERT, offset);
}

xvalue* xl6BufferBytesV1(void* raw, int64_t size)
{
    xbytesview view;
    if (!xl6BufferInput(raw, size, &view)) return NULL;
    xvalue* result = xrtValueBytes(view);
    xl6BufferAllocation(result != NULL);
    return result;
}
