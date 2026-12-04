#ifndef XL6_REGEX_SEARCH_H
#define XL6_REGEX_SEARCH_H
#include "xl6_text_internal.h"

static inline bool xl6RegexInput(void* regex, xstrview* text, int64_t start, int64_t size)
{
    if (!regex) { xrtSetErrorKind(XERR_ARGUMENT); return false; }
    if (!xl6TextSelect(text, size)) return false;
    if (start < 0 || (uint64_t)start > text->Size ||
        ((uint64_t)start < text->Size && ((unsigned char)text->Data[start] & 0xC0) == 0x80)) {
        xrtSetErrorKind(XERR_RANGE); return false;
    }
    return true;
}

#if !defined(XRT_SINGLE_HEADER) || defined(XRT_FEATURE_REGEX_MATCH)
/* The adapters pass locals and share the same dispatch, including the
 * byte offset on search and anchored matches. */
#define XL6_REGEX_MATCH_MODE_INVALID(mode, start) \
    ((mode) < 0 || (mode) > 2 || ((mode) == 2 && (start) != 0))
#define XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start) \
    ((mode) == 0 ? xrtRegexMatcherFind((matcher), (text), (size_t)(start)) : \
     (mode) == 1 ? xrtRegexMatcherAt((matcher), (text), (size_t)(start)) : xrtRegexMatcherFull((matcher), (text)))

static inline bool xl6RegexMatchPresent(void* regex, xstrview text, int64_t mode, int64_t start,
    int64_t size, bool* output)
{
    if (XL6_REGEX_MATCH_MODE_INVALID(mode, start)) { xrtSetErrorKind(XERR_RANGE); return false; }
    if (!xl6RegexInput(regex, &text, start, size)) return false;
    xregexmatcher* matcher = xrtRegexMatcherCreate(regex);
    if (!matcher) return false;
    xregexresult result = XL6_REGEX_MATCH_SEARCH(matcher, text, mode, start);
    xrtRegexMatcherFree(matcher);
    if (result == XREGEX_ERROR) return false;
    *output = result == XREGEX_MATCH;
    return true;
}
#endif
#endif
