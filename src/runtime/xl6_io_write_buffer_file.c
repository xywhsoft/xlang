#include "xl6_io_private.inc"

XL6_TEXT_API bool xl6_xrt_io_write_buffer_file(xstrview path, void* data, int64_t mode, int64_t limit)
{ xbytesview view; if (data == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
  view = xrtBufferView((xbuffer*)data); return xl6IoWriteFileView(path, view.Data, view.Size, mode, limit); }
