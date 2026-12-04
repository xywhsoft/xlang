#include "xl6_io_private.inc"

XL6_TEXT_API int64_t xl6_xrt_io_writer_write_buffer(void* handle, void* data, int64_t limit)
{ xbytesview view; if (data == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return -1; } view = xrtBufferView((xbuffer*)data); return xl6IoWriteSpan(handle, view, limit, false); }

XL6_TEXT_API bool xl6_xrt_io_writer_all_buffer(void* handle, void* data, int64_t limit)
{ xbytesview view; if (data == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return false; } view = xrtBufferView((xbuffer*)data); return xl6IoWriteSpan(handle, view, limit, true) >= 0; }
