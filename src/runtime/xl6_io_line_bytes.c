#include "xl6_io_line_private.h"

XL6_TEXT_API xvalue* xl6_xrt_io_lines_bytes(void* handle)
{ xlir_io_lines* l = (xlir_io_lines*)handle; xbytesview view;
  if (l == NULL || !l->hasLine) { xrtSetErrorKind(XERR_STATE); return NULL; }
  view.Data = (const unsigned char*)l->view.Text.Data; view.Size = l->view.Text.Size;
  return xrtValueBytes(view); }
