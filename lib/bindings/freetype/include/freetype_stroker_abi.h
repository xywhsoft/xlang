#pragma once

#include "freetype_outline_abi.h"
#include FT_STROKER_H

FT_Error xl_ft_stroker_new(void *font, void **output);
void xl_ft_stroker_done(void *handle);
FT_Error xl_ft_stroker_set(void *handle, FT_Fixed radius, FT_UInt cap, FT_UInt join, FT_Fixed miter_limit);
void xl_ft_stroker_rewind(void *handle);
FT_Error xl_ft_stroker_parse(void *handle, FT_Outline *outline, FT_Bool open);
FT_Error xl_ft_stroker_begin(void *handle, const FT_Vector *to, FT_Bool open);
FT_Error xl_ft_stroker_end(void *handle);
FT_Error xl_ft_stroker_line(void *handle, const FT_Vector *to);
FT_Error xl_ft_stroker_conic(void *handle, const FT_Vector *control, const FT_Vector *to);
FT_Error xl_ft_stroker_cubic(void *handle, const FT_Vector *first, const FT_Vector *second, const FT_Vector *to);
FT_Error xl_ft_stroker_counts(void *handle, FT_UInt *points, FT_UInt *contours);
FT_Error xl_ft_stroker_border_counts(void *handle, FT_UInt border, FT_UInt *points, FT_UInt *contours);
XL_FT_EXPORT FT_Error xl_ft_stroker_export(void *handle, void *destination, void **created);
XL_FT_EXPORT FT_Error xl_ft_stroker_export_border(void *handle, FT_UInt border, void *destination, void **created);
FT_Error xl_ft_stroke_copy(void *source, void *stroker, void **output);
FT_Error xl_ft_stroke_border_copy(void *source, void *stroker, FT_Bool inside, void **output);
FT_Error xl_ft_stroke_replace(void *source, void *stroker);
FT_Error xl_ft_stroke_border_replace(void *source, void *stroker, FT_Bool inside);

static inline void *xl_ft_stroker_owner(void *handle) { return handle; }

static inline FT_Error xl_ft_stroker_export_new(void *handle, void **created)
{
    return xl_ft_stroker_export(handle, NULL, created);
}

static inline FT_Error xl_ft_stroker_export_border_new(void *handle, FT_UInt border, void **created)
{
    return xl_ft_stroker_export_border(handle, border, NULL, created);
}

static inline FT_Error xl_ft_stroker_append(void *handle, void *destination)
{
    return xl_ft_stroker_export(handle, destination, NULL);
}

static inline FT_Error xl_ft_stroker_append_border(void *handle, FT_UInt border, void *destination)
{
    return xl_ft_stroker_export_border(handle, border, destination, NULL);
}
