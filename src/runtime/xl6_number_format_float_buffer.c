#include "src/runtime/xl6_number_format_internal.h"

bool xl6NumberBufferFloatFormatV1(void* buffer, double value, xstrview format, int64_t size)
{
    if (!buffer) {xrtSetErrorKind(XERR_ARGUMENT); return false;}
    return xl6NumberAppend(buffer, xl6NumberFloatFormatV1(value, format, size));
}
