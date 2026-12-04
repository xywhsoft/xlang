#include "xl6_io_private.inc"

static xvalue* xlir_io_read(void* handle, int64_t max, bool exact)
{ size_t count, done = 0; unsigned char* data = NULL; xvalue* result; xreader* r;
  if (!xlir_io_size(max, &count) || (r = xlir_io_reader_get(handle)) == NULL) return NULL;
  if (count != 0 && (data = (unsigned char*)xrtMalloc(count)) == NULL) return NULL;
  if (!(exact ? xrtReaderReadFull(r, data, count, &done) : xrtReaderRead(r, data, count, &done)))
    { xrtFree(data); return NULL; }
  result = xrtValueBytesTake(&data, done); xrtFree(data); return result; }

XL6_TEXT_API xvalue* xl6_xrt_io_reader_read(void* r, int64_t n) { return xlir_io_read(r, n, false); }

XL6_TEXT_API xvalue* xl6_xrt_io_reader_exact(void* r, int64_t n) { return xlir_io_read(r, n, true); }
