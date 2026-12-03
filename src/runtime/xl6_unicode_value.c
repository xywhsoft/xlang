#include "src/runtime/xl6_unicode_internal.h"

int64_t xl6UnicodeInvalidBytesV1(const xvalue* data, int64_t size)
{
    xstrview text;
    return xl6UnicodeBytes(data, size, &text) ? xl6UnicodeInvalid(text) : -1;
}
