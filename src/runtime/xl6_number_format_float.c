#include "src/runtime/xl6_text_internal.h"

xstrview xl6NumberFloatFormatV1(double value, xstrview format, int64_t size)
{
    size_t written = 0;
    if (!xl6TextSelectRaw(&format, size)) return xl6TextFailure;
    char* data = xrtNumFormatSized(value, format, &written);
    return xl6TextOwn(data, written);
}
