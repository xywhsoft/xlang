#include "xl6_io_line_private.h"

static bool linesTrace(const xvalue* value,xrtownershipvisitor visit,void* context)
{
    void* raw=NULL;
    if(!xrtValueGetHandle(value,&raw,NULL,NULL) || !raw)return false;
    const xlir_io_lines* lines=raw;
    return xl6IoContextTrace(lines->origin,lines->stream,lines->contextOwner,visit,context);
}
XL6_DEFINE_NATIVE_HANDLE_POLICY(xl6IoLinesHandlePolicyV1Get,xl6_xrt_io_lines_destroy,linesTrace)
