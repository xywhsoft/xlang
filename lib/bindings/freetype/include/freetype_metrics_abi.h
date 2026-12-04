#pragma once

#include "freetype_glyph_abi.h"
#include FT_ADVANCES_H
#include <string.h>

static inline size_t xl_ft_advance_element_size(void)
{
    return sizeof(FT_Fixed);
}

static inline FT_Error xl_ft_advance_buffer_at(FT_UInt index, const void *buffer, size_t bytes, FT_Fixed *out)
{
    if (!buffer || index >= bytes / sizeof(*out)) return FT_Err_Invalid_Argument;
    memcpy(out, (const unsigned char *)buffer + (size_t)index * sizeof(*out), sizeof(*out));
    return FT_Err_Ok;
}

FT_Error xl_ft_svg_advance(void *owner, FT_UInt glyph, FT_Int32 flags, FT_Fixed *out);
FT_Error xl_ft_advances_into(void *owner, FT_UInt start, FT_UInt count, FT_Int32 flags,
                             void *buffer, size_t bytes);
FT_Error xl_ft_advances_copy(void *owner, FT_UInt start, FT_UInt count, FT_Int32 flags, void **out);

static inline xbytesview xl_ft_unicode_points(const FT_UInt32 *points)
{
    _Static_assert(sizeof(FT_UInt32) == 4, "FreeType Unicode list element size");
    if (!points) return (xbytesview){0};
    const FT_UInt32 *end = points;
    while (*end) ++end;
    return (xbytesview){(void *)points, (size_t)(end - points) * sizeof(*points)};
}

static inline xbytesview xl_ft_variant_selectors(FT_Face face)
{
    return xl_ft_unicode_points(FT_Face_GetVariantSelectors(face));
}

static inline xbytesview xl_ft_variants_of_char(FT_Face face, FT_ULong code)
{
    return xl_ft_unicode_points(FT_Face_GetVariantsOfChar(face, code));
}

static inline xbytesview xl_ft_chars_of_variant(FT_Face face, FT_ULong selector)
{
    return xl_ft_unicode_points(FT_Face_GetCharsOfVariant(face, selector));
}

static inline FT_UInt32 xl_ft_unicode_point_at(FT_UInt index, const void *buffer, size_t bytes)
{
    FT_UInt32 point = 0;
    if (index < bytes / sizeof(point))
        memcpy(&point, (const unsigned char *)buffer + (size_t)index * sizeof(point), sizeof(point));
    return point;
}
