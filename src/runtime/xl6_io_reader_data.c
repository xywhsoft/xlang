#include "xl6_io_read_bytes.h"

#ifdef XL6_IO_READ_AS_SPAN
XL6_TEXT_API bool xl6_xrt_io_reader_read_span(void* handle, int64_t max, bool exact XL6_IO_READ_OUT)
#else
static xvalue* xlir_io_read(void* handle, int64_t max, bool exact)
#endif
{
    size_t count, done = 0;
    bytes data = NULL;
    xreader* reader;
    XL6_IO_READ_INIT();
    if (!xlir_io_size(max, &count) || (reader = xlir_io_reader_get(handle)) == NULL)
        return XL6_IO_READ_FAILURE;
    if (count != 0 && (data = (bytes)xrtMalloc(count)) == NULL)
        return XL6_IO_READ_FAILURE;
    if (!(exact ? xrtReaderReadFull(reader, data, count, &done) : xrtReaderRead(reader, data, count, &done))) {
        xrtFree(data);
        return XL6_IO_READ_FAILURE;
    }
    XL6_IO_READ_RETURN(data, done);
}

#ifndef XL6_IO_READ_AS_SPAN
XL6_TEXT_API xvalue* xl6_xrt_io_reader_read(void* r, int64_t n) { return xlir_io_read(r, n, false); }

XL6_TEXT_API xvalue* xl6_xrt_io_reader_exact(void* r, int64_t n) { return xlir_io_read(r, n, true); }
#endif
