#include "xl6_io_read_bytes.h"

#ifdef XL6_IO_READ_AS_SPAN
XL6_TEXT_API bool xl6_xrt_io_reader_all_span(void* handle, int64_t limit XL6_IO_READ_OUT)
#else
XL6_TEXT_API xvalue* xl6_xrt_io_reader_all(void* handle, int64_t limit)
#endif
{
    xreader* reader;
    xbuffer* buffer;
    size_t max, size = 0;
    bytes data;
    XL6_IO_READ_INIT();
    if (!xlir_io_size(limit, &max) || (reader = xlir_io_reader_get(handle)) == NULL)
        return XL6_IO_READ_FAILURE;
    buffer = xrtReaderReadAll(reader, max);
    if (buffer == NULL) return XL6_IO_READ_FAILURE;
    data = xrtBufferTake(buffer, &size, NULL);
    xrtBufferDestroy(buffer);
    XL6_IO_READ_RETURN(data, size);
}
