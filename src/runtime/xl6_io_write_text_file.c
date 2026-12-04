#include "xl6_io_private.inc"

bool xl6IoWriteFileView(xstrview path, const void* data, size_t actual, int64_t mode, int64_t limit)
{ const char* name; xfile file; xwriter* writer; uint32_t flags; size_t count;
  bool written, closed; xerror* error;
  if (mode < 0 || mode > 2 || limit < -1)
    { xrtSetErrorKind(XERR_RANGE); return false; }
  if (data == NULL && actual != 0)
    { xrtSetErrorKind(XERR_ARGUMENT); return false; }
  count = limit >= 0 && (uint64_t)limit < actual ? (size_t)limit : actual;
  name = xl6IoPath(path); if (name == NULL) return false;
  flags = XFILE_WRITE | XFILE_CREATE | (mode == 0 ? XFILE_EXCLUSIVE :
    mode == 1 ? XFILE_TRUNCATE : XFILE_APPEND);
  file = xrtOpen(name, flags); if (file == NULL) return false;
  writer = xrtWriterTakeFile(&file);
  if (writer == NULL) { error = xrtTakeError(); (void)xrtClose(file);
    xl6IoRestoreFailure(error); return false; }
  written = xrtWriterWriteFull(writer, data, count, NULL) && xrtWriterFlush(writer);
  error = !written ? xrtTakeError() : NULL; closed = xrtWriterDestroy(writer);
  if (!written) { xl6IoRestoreFailure(error); }
  return written && closed; }

XL6_TEXT_API bool xl6_xrt_io_write_text_file(xstrview path, xstrview data, int64_t mode, int64_t limit)
{ return xl6IoWriteFileView(path, data.Data, data.Size, mode, limit); }
