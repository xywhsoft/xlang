#include "src/runtime/xl6_text_internal.h"

xvalue* xl6TextBytesV1(xstrview text, int64_t size)
{
    if (!xl6TextSelectRaw(&text, size)) return NULL;
    return xrtValueBytes((xbytesview){(const unsigned char*)text.Data, text.Size});
}
