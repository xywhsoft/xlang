#include "src/runtime/xl6_integer_convert.h"
#include "src/runtime/xl6_numeric_convert_internal.h"

bool xl6IntegerParseText(xstrview text, unsigned profile, uint64_t* output)
{
    static const uint64_t unsignedMax[] = {UINT8_MAX, UINT16_MAX, UINT32_MAX, UINT64_MAX};
    static const int64_t signedMin[] = {INT8_MIN, INT16_MIN, INT32_MIN, INT64_MIN};
    static const int64_t signedMax[] = {INT8_MAX, INT16_MAX, INT32_MAX, INT64_MAX};
    if (profile < XL6_INTEGER_SIGNED_8 || profile > XL6_INTEGER_UNSIGNED_64 ||
        (!text.Data && text.Size)) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    if (!text.Data) text.Data = "";
    unsigned width = (profile - XL6_INTEGER_SIGNED_8) / 2;
    if (!(profile & 1u)) {
        uint64_t value;
        if (xrtUIntParse(text, 10, XNUMBER_PARSE_SPACE, &value)) {
            if (value > unsignedMax[width]) return xl6NumericConvertRange();
            *output = value;
            return true;
        }
    } else {
        int64_t value;
        if (xrtIntParse(text, 10, XNUMBER_PARSE_SPACE, &value)) {
            if (value < signedMin[width] || value > signedMax[width]) return xl6NumericConvertRange();
            memcpy(output, &value, sizeof(value));
            return true;
        }
    }
    xl6NumberParseError();
    return false;
}

bool xl6IntegerTextConvertV1(xstrview text, unsigned profile, void* output)
{
    xl6_error_scope scope = {0};
    uint64_t value = 0;
    if (!xl6NumericConvertBegin(&scope)) return false;
    if (!output) xrtSetErrorKind(XERR_ARGUMENT);
    bool ok = output && xl6IntegerParseText(text, profile, &value);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    memcpy(output, &value, sizeof(value));
    return true;
}
