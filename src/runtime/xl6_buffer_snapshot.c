#include "src/runtime/xl6_buffer_internal.h"

/* The compiler consumes this as C-owned bytes. It can outlive or be read
 * after changes to the Buffer, so it owns a copy of the selected prefix. */
bool xl6BufferBytesSnapshotV1(void* raw, int64_t size, xbytesview* output)
{
    xbytesview view;
    if (!xl6BufferInput(raw, size, &view)) return false;
    unsigned char* data = xrtMalloc(view.Size ? view.Size : 1);
    if (!xl6BufferAllocation(data != NULL)) return false;
    if (view.Size) memcpy(data, view.Data, view.Size);
    *output = (xbytesview){data, view.Size};
    return true;
}
