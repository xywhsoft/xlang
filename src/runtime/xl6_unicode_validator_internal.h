#ifndef XL6_UNICODE_VALIDATOR_INTERNAL_H
#define XL6_UNICODE_VALIDATOR_INTERNAL_H
#include "xl6_unicode_internal.h"
#include "xl6_text_thread.h"

typedef struct XL6_Utf8Validator {
    XL6_TextThreadOwner thread;
    xutf8state state;
    bool finished;
} XL6_Utf8Validator;

static inline XL6_Utf8Validator* xl6UnicodeValidatorCheck(void* handle)
{
    XL6_Utf8Validator* validator = handle;
    if (!validator) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    return xl6TextThreadCheck(&validator->thread) ? validator : NULL;
}

static inline int64_t xl6UnicodeValidatorFeedText(XL6_Utf8Validator* validator, xstrview text, bool final)
{
    if (validator->finished) { xrtSetErrorKind(XERR_STATE); return XUTF_INVALID; }
    /* Keep offsets in the language integer domain before committing input. */
    if (text.Size > (uint64_t)INT64_MAX - validator->state.Total) {
        xrtSetErrorKind(XERR_RANGE); return XUTF_INVALID;
    }
    xutfstatus status = xrtUtf8StateFeed(&validator->state, text, final);
    if (final) validator->finished = true;
    return (int64_t)status;
}
#endif
