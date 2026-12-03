#ifndef XL6_NUMERIC_CONVERT_INTERNAL_H
#define XL6_NUMERIC_CONVERT_INTERNAL_H
#include "xl6_number_internal.h"
#include "src/api/xl_foreign_error.h"

static inline bool xl6NumericConvertBegin(xl6_error_scope* scope)
{
    if (xl6ErrorScopeBegin(scope)) return true;
    xl6ErrorScopePropagateFailure((xl6_error_result){false, xrtTakeError()});
    return false;
}

static inline bool xl6NumericConvertEnd(xl6_error_scope* scope, bool ok)
{
    if (!ok || xrtGetError()) xl6ErrorScopeCaptureFailure(scope);
    xl6_error_result result = xl6ErrorScopeEnd(scope);
    if (!result.ok) xl6ErrorScopePropagateFailure(result);
    return result.ok;
}

static inline bool xl6NumericConvertRange(void)
{
    /* Same structured diagnostic as xrtTypeConvert's numeric range check. */
    xerrordesc description = {0};
    description.Kind = XERR_RANGE;
    description.Domain = "xrt.type-convert";
    description.Code = XTYPE_CONVERT_ERROR_RANGE;
    description.Operation = "convert";
    description.Message = "the source value is outside the target representation";
    xerror* error = xrtErrorBuild(&description);
    if (error) xrtSetErrorTake(error);
    return false;
}

/* Internal readers write into scratch storage while the caller owns the error scope. */
bool xl6IntegerParseText(xstrview text, unsigned profile, uint64_t* output);
bool xl6Float32Narrow(double source, float* output);
#endif
