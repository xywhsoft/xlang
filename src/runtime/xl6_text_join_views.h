#ifndef XL6_TEXT_JOIN_VIEWS_H
#define XL6_TEXT_JOIN_VIEWS_H

#include "xl6_text_internal.h"

/* The caller owns all string data and the temporary descriptors. Prefix
 * selection updates only the descriptors, before joining into one result. */
static inline xstrview xl6TextJoinViews(
    xstrview separator, int64_t separatorSize, int64_t itemSize, xstrview* items, size_t count)
{
    if (!xl6TextSelect(&separator, separatorSize)) return xl6TextFailure;
    if (itemSize < -1) {
        xrtSetErrorKind(XERR_RANGE);
        return xl6TextFailure;
    }
    for (size_t i = 0; i < count; ++i)
        if (!xl6TextSelect(&items[i], itemSize)) return xl6TextFailure;
    size_t size = 0;
    char* result = xrtStrJoinSized(separator, items, count, &size);
    return xl6TextOwn(result, size);
}

#endif
