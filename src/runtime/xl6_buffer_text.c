#include "src/runtime/xl6_buffer_internal.h"

xstrview xl6BufferTextV1(void* raw, int64_t size)
{
    xbytesview view;
    if (!xl6BufferInput(raw, size, &view)) return xl6TextFailure;
    xstrview text = {(const char*)view.Data, view.Size};
    if (!xl6TextSelect(&text, -1)) return xl6TextFailure;
    return xl6TextCopy(text);
}
