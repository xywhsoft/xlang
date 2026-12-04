#if (defined(XL6_IO_READ_FILE_AS_SPAN) && !defined(XL6_IO_READ_FILE_SPAN_IMPL_H)) || \
    (!defined(XL6_IO_READ_FILE_AS_SPAN) && !defined(XL6_IO_READ_FILE_BOXED_IMPL_H))
#include "xl6_io_path.h"

/* Share the read and close sequence with the boxed entry. A successful
 * empty read can own a null data pointer, so the span returns a status. */
#ifdef XL6_IO_READ_FILE_AS_SPAN
#define XL6_IO_READ_FILE_SPAN_IMPL_H
#define XL6_IO_READ_FILE_FAILURE false
static inline bool xl6IoReadFileSpan(xstrview path, int64_t limit, xbytesview* output)
#else
#define XL6_IO_READ_FILE_BOXED_IMPL_H
#define XL6_IO_READ_FILE_FAILURE NULL
XL6_TEXT_API xvalue* xl6_xrt_io_read_file(xstrview path, int64_t limit)
#endif
{
    if (limit < 0 || (uint64_t)limit > SIZE_MAX) {
        xrtSetErrorKind(XERR_RANGE);
        return XL6_IO_READ_FILE_FAILURE;
    }
    const char* name = xl6IoPath(path);
    if (!name) return XL6_IO_READ_FILE_FAILURE;
    xreader* reader = xrtReaderOpen(name);
    if (!reader) return XL6_IO_READ_FILE_FAILURE;

    xbuffer* buffer = xrtReaderReadAll(reader, (size_t)limit);
    xerror* error = buffer ? NULL : xrtTakeError();
    bool closed = xrtReaderDestroy(reader);
    if (!buffer) xl6IoRestoreFailure(error);
    if (!buffer || !closed) {
        xrtBufferDestroy(buffer);
        return XL6_IO_READ_FILE_FAILURE;
    }

    size_t size = 0;
    bytes data = xrtBufferTake(buffer, &size, NULL);
    xrtBufferDestroy(buffer);
#ifdef XL6_IO_READ_FILE_AS_SPAN
    *output = (xbytesview){data, size};
    return true;
#else
    xvalue* result = xrtValueBytesTake(&data, size);
    if (data) xrtFree(data);
    return result;
#endif
}
#undef XL6_IO_READ_FILE_FAILURE
#endif
