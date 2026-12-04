#include "xl6_io_private.inc"

#include "xl6_io_reader_snapshot.h"

XL6_TEXT_API void* xl6_xrt_io_reader_bytes(const xvalue* data, int64_t limit)
{ xbytesview view = {0}; if (!xrtValueGetBytes(data, &view)) { xrtSetErrorKind(XERR_TYPE); return NULL; }
  return xl6IoReaderSnapshot(view, limit); }

XL6_TEXT_API void* xl6_xrt_io_reader_buffer(void* data, int64_t limit)
{ if (data == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
  xbytesview view = xrtBufferView((xbuffer*)data);
  return xl6IoReaderSnapshot(view, limit); }
