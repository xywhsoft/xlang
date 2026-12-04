#include "xl6_io_private.inc"

XL6_TEXT_API xvalue* xl6_xrt_io_reader_all(void* handle, int64_t limit)
{ xreader* r; xbuffer* buffer; size_t max, size = 0; unsigned char* data; xvalue* value;
  if (!xlir_io_size(limit, &max) || (r = xlir_io_reader_get(handle)) == NULL) return NULL;
  buffer = xrtReaderReadAll(r, max); if (buffer == NULL) return NULL;
  data = xrtBufferTake(buffer, &size, NULL); xrtBufferDestroy(buffer);
  value = xrtValueBytesTake(&data, size); xrtFree(data); return value; }
