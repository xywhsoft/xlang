#include "src/runtime/xl6_integer_convert.h"
#include "src/runtime/xl6_native_scalar_profile.h"
#include "src/runtime/xl6_numeric_convert_internal.h"

static const xrttype* integerTarget(unsigned profile)
{
    switch (profile) {
    case XL6_INTEGER_SIGNED_8: return xrtTypeInt8();
    case XL6_INTEGER_UNSIGNED_8: return xrtTypeUInt8();
    case XL6_INTEGER_SIGNED_16: return xrtTypeInt16();
    case XL6_INTEGER_UNSIGNED_16: return xrtTypeUInt16();
    case XL6_INTEGER_SIGNED_32: return xrtTypeInt32();
    case XL6_INTEGER_UNSIGNED_32: return xrtTypeUInt32();
    case XL6_INTEGER_SIGNED_64: return xrtTypeInt64();
    case XL6_INTEGER_UNSIGNED_64: return xrtTypeUInt64();
    default: return NULL;
    }
}

static void publish(unsigned profile, const XL6_NativeScalarScratchV1* value, void* output)
{
    int64_t integer = 0;
    switch (profile) {
    case XL6_INTEGER_SIGNED_8: integer = value->i8; break;
    case XL6_INTEGER_UNSIGNED_8: integer = value->u8; break;
    case XL6_INTEGER_SIGNED_16: integer = value->i16; break;
    case XL6_INTEGER_UNSIGNED_16: integer = value->u16; break;
    case XL6_INTEGER_SIGNED_32: integer = value->i32; break;
    case XL6_INTEGER_UNSIGNED_32: integer = value->u32; break;
    case XL6_INTEGER_SIGNED_64: integer = value->i64; break;
    case XL6_INTEGER_UNSIGNED_64: memcpy(output, &value->u64, sizeof(value->u64)); return;
    }
    memcpy(output, &integer, sizeof(integer));
}

bool xl6IntegerValueConvertV1(const xvalue* source, unsigned profile, uint64_t reflectionIdentity, void* output)
{
    xl6_error_scope scope = {0}; XL6_NativeScalarScratchV1 input = {0}, value = {0};
    if (!xl6NumericConvertBegin(&scope)) return false;
    const xrttype* target = integerTarget(profile); const xrttype* from = NULL; bool ok = false;
    if (!target || !reflectionIdentity || !output) xrtSetErrorKind(XERR_ARGUMENT);
    else {
        xvaluetype tag = source ? xrtValueType(source) : XVALUE_NULL;
        if (tag == XVALUE_INVALID) xl6ErrorScopeCaptureFailure(&scope);
        else if (source && xrtValueTypeId(source) == reflectionIdentity) xrtSetErrorKind(XERR_TYPE);
        else switch (tag) {
        case XVALUE_NULL: from = xrtTypeInt64(); ok = true; break;
        case XVALUE_BOOL: from = xrtTypeBool(); ok = xrtValueGetBool(source, &input.boolean); break;
        case XVALUE_INT: from = xrtTypeInt64(); ok = xrtValueGetInt(source, &input.i64); break;
        case XVALUE_UINT: from = xrtTypeUInt64(); ok = xrtValueGetUInt(source, &input.u64); break;
        case XVALUE_FLOAT: from = xrtTypeFloat64(); ok = xrtValueGetFloat(source, &input.f64); break;
        case XVALUE_STRING: {
            xstrview text = {0};
            uint64_t parsed = 0;
            ok = xrtValueGetString(source, &text) && xl6IntegerParseText(text, profile, &parsed);
            if (!xl6NumericConvertEnd(&scope, ok)) return false;
            memcpy(output, &parsed, sizeof(parsed));
            return true;
        }
        default: xrtSetErrorKind(XERR_TYPE); break;
        }
        if (ok && from) ok = xrtTypeConvert(from, &input, target, &value, XTYPE_CONVERT_EXPLICIT);
    }
    if (!xl6NumericConvertEnd(&scope, ok)) return false;
    publish(profile, &value, output);
    return true;
}
