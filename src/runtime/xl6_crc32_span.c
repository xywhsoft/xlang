#include "src/runtime/xl6_crc32_internal.h"
#include "src/runtime/xl6_buffer_internal.h"

/* Synchronous readonly span: the caller keeps the input owner alive. */
int64_t xl6Crc32BytesSpanV1(uint64_t previous, xbytesview value, int64_t size)
{
    xbytesview view;
    if (!xl6Crc32Previous(previous) || !xl6BufferSpanInput(value, size, &view)) return 0;
    return xrtCrc32Update((uint32_t)previous, view.Data, view.Size);
}
