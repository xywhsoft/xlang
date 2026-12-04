#include "xl6_io_private.inc"

XL6_TEXT_API int64_t xl6_xrt_io_writer_bytes(void* handle, const xvalue* data, int64_t limit)
{ xbytesview view = {0}; if (!xrtValueGetBytes(data, &view)) { xrtSetErrorKind(XERR_TYPE); return -1; } return xl6IoWriteSpan(handle, view, limit, false); }

XL6_TEXT_API bool xl6_xrt_io_writer_all_bytes(void* handle, const xvalue* data, int64_t limit)
{ xbytesview view = {0}; if (!xrtValueGetBytes(data, &view)) { xrtSetErrorKind(XERR_TYPE); return false; } return xl6IoWriteSpan(handle, view, limit, true) >= 0; }
