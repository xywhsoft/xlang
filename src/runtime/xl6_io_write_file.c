#include "xl6_io_private.inc"

XL6_TEXT_API bool xl6_xrt_io_write_file(xstrview path, const xvalue* data, int64_t mode, int64_t limit)
{ xbytesview view = {0}; if (data == NULL || !xrtValueGetBytes(data, &view))
    { xrtSetErrorKind(XERR_TYPE); return false; }
  return xl6IoWriteFileView(path, view.Data, view.Size, mode, limit); }
