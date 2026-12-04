#include "xl6_unicode_validator_internal.h"
#include "xl6_native_handle.h"
#include "src/api/xl_foreign_error.h"

int64_t xl6UnicodeValidatorFeedV1(void* handle, const xvalue* data, bool final, int64_t size)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    xstrview text;
    if (!validator || !xl6UnicodeBytes(data, size, &text)) return XUTF_INVALID;
    return xl6UnicodeValidatorFeedText(validator, text, final);
}

/* Resident policy: terminal Drop runs after the phased handle is detached. */
XL6_DEFINE_NATIVE_LEAF_HANDLE_POLICY(xl6UnicodeValidatorHandlePolicyV1Get,xl6UnicodeValidatorDestroyV1)
