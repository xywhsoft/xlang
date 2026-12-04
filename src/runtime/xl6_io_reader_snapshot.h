#ifndef XL6_IO_READER_SNAPSHOT_H
#define XL6_IO_READER_SNAPSHOT_H
#include "xl6_io_handle.h"

/* Both ABIs take the same snapshot. The input span is used only here. */
static inline void* xl6IoReaderSnapshot(xbytesview view, int64_t limit)
{
    if (!xlir_io_count(limit, view.Size, &view.Size)) return NULL;
    xbuffer* buffer = xrtBufferFrom(view);
    if (!buffer) return NULL;
    xreader* stream = xrtReaderTakeBuffer(&buffer);
    if (!stream) {
        xerror* error = xrtTakeError();
        xrtBufferDestroy(buffer);
        xl6IoRestoreFailure(error);
        return NULL;
    }
    return xlir_io_reader_take(stream);
}
#endif
