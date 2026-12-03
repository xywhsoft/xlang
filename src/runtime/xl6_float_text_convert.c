#include "src/runtime/xl6_float_convert.h"
#include "src/runtime/xl6_numeric_convert_internal.h"
#include <float.h>
#include <math.h>

bool xl6Float32Narrow(double source, float* output)
{
    /* Preserve signed infinity, NaN and signed zero. Reject finite overflow
     * before the C cast, matching the explicit XRT conversion contract. */
    if (isinf(source)) {
        *output = signbit(source) ? -INFINITY : INFINITY;
        return true;
    }
    if (source == source && (source > FLT_MAX || source < -FLT_MAX)) return xl6NumericConvertRange();
    *output = (float)source;
    return true;
}

static bool parse(xstrview text, double* output)
{
    if (!text.Data && text.Size) {
        xrtSetErrorKind(XERR_ARGUMENT);
        return false;
    }
    if (!text.Data) text.Data = "";
    if (xrtNumParse(text, XNUMBER_PARSE_SPACE | XNUMBER_PARSE_SPECIAL, output)) return true;
    xl6NumberParseError();
    return false;
}

bool xl6Float32TextConvertV1(xstrview text, float* output)
{
    xl6_error_scope scope = {0};
    float value = 0;
    double parsed;
    if (!xl6NumericConvertBegin(&scope)) return false;
    if (!output) xrtSetErrorKind(XERR_ARGUMENT);
    bool ok = output && parse(text, &parsed) && xl6Float32Narrow(parsed, &value);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    *output = value;
    return true;
}

bool xl6Float32ConvertV1(double source, float* output)
{
    xl6_error_scope scope = {0};
    float value = 0;
    if (!xl6NumericConvertBegin(&scope)) return false;
    if (!output) xrtSetErrorKind(XERR_ARGUMENT);
    bool ok = output && xl6Float32Narrow(source, &value);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    *output = value;
    return true;
}

bool xl6Float64TextConvertV1(xstrview text, double* output)
{
    xl6_error_scope scope = {0};
    double value = 0;
    if (!xl6NumericConvertBegin(&scope)) return false;
    if (!output) xrtSetErrorKind(XERR_ARGUMENT);
    bool ok = output && parse(text, &value);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    *output = value;
    return true;
}
