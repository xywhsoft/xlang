#include "xl6_unicode_validator_internal.h"
void* xl6UnicodeValidatorCreateV1(void)
{
    XL6_Utf8Validator* validator = xrtCalloc(1, sizeof(*validator));
    if (!validator) return NULL;
    if (!xl6TextThreadInit(&validator->thread)) { xrtFree(validator); return NULL; }
    xrtUtf8StateInit(&validator->state); return validator;
}
void xl6UnicodeValidatorDestroyV1(void* handle)
{
    XL6_Utf8Validator* validator=handle;
    if (validator) { xl6TextThreadDrop(&validator->thread); xrtFree(validator); }
} /* Final retirement may occur on another thread. */
void xl6UnicodeValidatorResetV1(void* handle)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    if (!validator) return;
    xrtUtf8StateInit(&validator->state); validator->finished = false;
}
int64_t xl6UnicodeValidatorErrorV1(void* handle)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    if (!validator) return -1;
    size_t error = xrtUtf8StateError(&validator->state);
    return error == XRT_NPOS ? -1 : (int64_t)error;
}
int64_t xl6UnicodeValidatorTotalV1(void* handle)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    return validator ? (int64_t)validator->state.Total : 0;
}
bool xl6UnicodeValidatorFinishedV1(void* handle)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    return validator && validator->finished;
}

/* Synchronous input spans; no preliminary managed bytes allocation. */
int64_t xl6UnicodeValidatorFeedSpanV1(void* handle, xbytesview data, bool final, int64_t size)
{
    XL6_Utf8Validator* validator = xl6UnicodeValidatorCheck(handle);
    xstrview text;
    if (!validator || !xl6UnicodeSpan(data, size, &text)) return XUTF_INVALID;
    return xl6UnicodeValidatorFeedText(validator, text, final);
}
