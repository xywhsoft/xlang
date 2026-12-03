#include "src/runtime/xl6_number_format_internal.h"

bool xl6NumberBufferIntFormatV1(void* buffer, int64_t value, xstrview format, int64_t size)
{
    if (!buffer) {xrtSetErrorKind(XERR_ARGUMENT); return false;}
    return xl6NumberAppend(buffer, xl6NumberIntFormatV1(value, format, size));
}
bool xl6NumberBufferUIntFormatV1(void* buffer, uint64_t value, xstrview format, int64_t size)
{
    if (!buffer) {xrtSetErrorKind(XERR_ARGUMENT); return false;}
    return xl6NumberAppend(buffer, xl6NumberUIntFormatV1(value, format, size));
}
