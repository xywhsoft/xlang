#include "src/runtime/xl6_float_convert.h"
#include "src/runtime/xl6_numeric_convert_internal.h"

bool xl6Float64ValueConvertV1(const xvalue* source, uint64_t reflectionIdentity, double* output)
{
    xl6_error_scope scope = {0};
    double value = 0;
    bool ok = false;
    if (!xl6ErrorScopeBegin(&scope)) return false;
    if (!output || !reflectionIdentity) xrtSetErrorKind(XERR_ARGUMENT);
    else if (!source || xrtValueTypeId(source) == reflectionIdentity) xrtSetErrorKind(XERR_TYPE);
    else if (xrtValueType(source) == XVALUE_STRING) {
        xstrview text = {0};
        ok = xrtValueGetString(source, &text);
        if (!ok) xl6ErrorScopeCaptureFailure(&scope);
        else ok = xl6Float64TextConvertV1(text, &value);
    } else ok = xrtValueConvertTo(source, xrtTypeFloat64(), &value, XTYPE_CONVERT_EXPLICIT);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    *output = value;
    return true;
}

bool xl6Float32ValueConvertV2(const xvalue* source, uint64_t reflectionIdentity, float* output)
{
    xl6_error_scope scope = {0}; float value = 0; bool ok = false;
    if (!xl6ErrorScopeBegin(&scope)) return false;
    if (!output || !reflectionIdentity) xrtSetErrorKind(XERR_ARGUMENT);
    else if (!source) xrtSetErrorKind(XERR_TYPE);
    else if (xrtValueTypeId(source) == reflectionIdentity) xrtSetErrorKind(XERR_TYPE);
    else if (xrtValueType(source) == XVALUE_STRING) {
        xstrview text = {0};
        ok = xrtValueGetString(source, &text);
        if (!ok) xl6ErrorScopeCaptureFailure(&scope);
        else ok = xl6Float32TextConvertV1(text, &value);
    } else if (xrtValueType(source) == XVALUE_FLOAT) {
        double number = 0;
        ok = xrtValueGetFloat(source, &number);
        if (!ok) xl6ErrorScopeCaptureFailure(&scope);
        else ok = xl6Float32Narrow(number, &value);
    } else if (xrtValueType(source) == XVALUE_INT || xrtValueType(source) == XVALUE_TIME) {
        int64_t number = 0;
        ok = xrtValueType(source) == XVALUE_INT
            ? xrtValueGetInt(source, &number) : xrtValueGetTime(source, &number);
        if (!ok) xl6ErrorScopeCaptureFailure(&scope);
        /* All 64-bit integers fit binary32's finite range. Convert directly:
         * an intermediate double can round a large integer to a binary32
         * halfway value and then round it a second time in the wrong direction. */
        else value = (float)number;
    } else if (xrtValueType(source) == XVALUE_UINT) {
        uint64_t number = 0;
        ok = xrtValueGetUInt(source, &number);
        if (!ok) xl6ErrorScopeCaptureFailure(&scope);
        else value = (float)number;
    } else ok = xrtValueConvertTo(source, xrtTypeFloat32(), &value, XTYPE_CONVERT_EXPLICIT);
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    *output = value;
    return true;
}
