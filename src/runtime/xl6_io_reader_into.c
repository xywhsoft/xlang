#include "xl6_io_private.inc"

XL6_TEXT_API int64_t xl6_xrt_io_reader_into(void* handle, void* target, int64_t limit)
{ xreader* r; xbuffer* buffer = (xbuffer*)target; size_t max, old, done = 0; xbytesview view;
  if (!xlir_io_size(limit, &max) || (r = xlir_io_reader_get(handle)) == NULL) return -1;
  if (buffer == NULL) { xrtSetErrorKind(XERR_ARGUMENT); return -1; }
  old = xrtBufferView(buffer).Size;
  if (max > SIZE_MAX - old) { xrtSetErrorKind(XERR_RANGE); return -1; }
  if (!xrtBufferResize(buffer, old + max)) return -1;
  view = xrtBufferView(buffer);
  if (!xrtReaderRead(r, max != 0 ? (unsigned char*)view.Data + old : NULL, max, &done))
    { (void)xrtBufferResize(buffer, old); return -1; }
  (void)xrtBufferResize(buffer, old + done); return (int64_t)done; }
