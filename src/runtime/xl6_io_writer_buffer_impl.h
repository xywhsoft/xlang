#if (defined(XL6_IO_WRITER_BUFFER_AS_SPAN) && !defined(XL6_IO_WRITER_BUFFER_SPAN_IMPL_H)) || \
    (!defined(XL6_IO_WRITER_BUFFER_AS_SPAN) && !defined(XL6_IO_WRITER_BUFFER_VALUE_IMPL_H))
#include "xl6_io_handle.h"

#ifndef XL6_IO_WRITER_BUFFER_DROP_H
#define XL6_IO_WRITER_BUFFER_DROP_H
static void xlir_io_buffer_drop(void* owner) { xrtBufferDestroy((xbuffer*)owner); }
#endif

#ifdef XL6_IO_WRITER_BUFFER_AS_SPAN
#define XL6_IO_WRITER_BUFFER_SPAN_IMPL_H
static inline void* xl6IoBufferWriter(void)
#else
#define XL6_IO_WRITER_BUFFER_VALUE_IMPL_H
XL6_TEXT_API void* xl6_xrt_io_writer_buffer(void)
#endif
{
    xbuffer* buffer = xrtBufferCreate();
    if (!buffer) return NULL;
    return xlir_io_writer_take(xrtWriterFromBuffer(buffer), buffer, xlir_io_buffer_drop);
}

/* Closing the stream leaves the backing Buffer owned by the writer until
 * destruction. Every snapshot owns its data, including after further writes. */
#ifdef XL6_IO_WRITER_BUFFER_AS_SPAN
#define XL6_IO_WRITER_SNAPSHOT_FAILURE false
static inline bool xl6IoBufferWriterSnapshot(void* handle, xbytesview* output)
#else
#define XL6_IO_WRITER_SNAPSHOT_FAILURE NULL
XL6_TEXT_API xvalue* xl6_xrt_io_writer_to_bytes(void* handle)
#endif
{
    xlir_io_writer* writer = handle;
    if (!writer || !writer->owner || !writer->drop) {
        xrtSetErrorKind(XERR_STATE);
        return XL6_IO_WRITER_SNAPSHOT_FAILURE;
    }
#ifdef XL6_IO_WRITER_BUFFER_AS_SPAN
    xbytesview view = xrtBufferView((xbuffer*)writer->owner);
    unsigned char* data = xrtMalloc(view.Size ? view.Size : 1);
    if (!data) return false;
    if (view.Size) memcpy(data, view.Data, view.Size);
    *output = (xbytesview){data, view.Size};
    return true;
#else
    return xrtValueBytes(xrtBufferView((xbuffer*)writer->owner));
#endif
}
#undef XL6_IO_WRITER_SNAPSHOT_FAILURE
#endif
