#pragma once

#include "freetype_glyph_abi.h"
#include FT_OUTLINE_H
#include FT_BBOX_H

typedef int (*xl_ft_outline_point_visit)(FT_Pos x, FT_Pos y, void *user);
typedef int (*xl_ft_outline_conic_visit)(FT_Pos cx, FT_Pos cy, FT_Pos x, FT_Pos y, void *user);
typedef int (*xl_ft_outline_cubic_visit)(FT_Pos c1x, FT_Pos c1y, FT_Pos c2x, FT_Pos c2y,
                                        FT_Pos x, FT_Pos y, void *user);

static inline FT_Outline *xl_ft_outline(FT_Glyph glyph)
{
    return glyph->format == FT_GLYPH_FORMAT_OUTLINE ? &((FT_OutlineGlyph)glyph)->outline : NULL;
}

static inline FT_Vector xl_ft_outline_point(const FT_Outline *outline, FT_UInt index)
{
    return outline->points[index];
}

static inline FT_Byte xl_ft_outline_tag(const FT_Outline *outline, FT_UInt index)
{
    return outline->tags[index];
}

static inline FT_UShort xl_ft_outline_end(const FT_Outline *outline, FT_UInt index)
{
    return outline->contours[index];
}

static inline FT_Int xl_ft_curve_tag(FT_Byte tag) { return FT_CURVE_TAG(tag); }

FT_Error xl_ft_outline_replace(FT_Glyph glyph, const FT_Vector *points, const uint8_t *tags, int point_count,
                               const uint16_t *ends, int contour_count, FT_Int flags);
FT_Error xl_ft_outline_decompose(FT_Outline *outline, FT_Int shift, FT_Pos delta,
                                 xl_ft_outline_point_visit move, void *move_user,
                                 xl_ft_outline_point_visit line, void *line_user,
                                 xl_ft_outline_conic_visit conic, void *conic_user,
                                 xl_ft_outline_cubic_visit cubic, void *cubic_user);
