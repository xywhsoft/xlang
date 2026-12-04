#pragma once

#include "freetype_glyph_abi.h"
#include FT_MULTIPLE_MASTERS_H
#include <limits.h>
#include <string.h>

/* Only the compiler-visible storage member crosses the xlang value boundary. */
typedef union {
    FT_Multi_Master native;
    unsigned long long words[13];
} xl_ft_master;

typedef struct { FT_UInt axes, designs; } xl_ft_master_info;
typedef struct { FT_Long minimum, maximum; } xl_ft_master_axis;
typedef struct { FT_UInt axes, designs, instances; } xl_ft_variation_info;
typedef struct {
    FT_Fixed minimum, default_value, maximum;
    FT_ULong tag;
    FT_UInt name_id;
} xl_ft_variation_axis;
typedef struct { FT_UInt name_id, postscript_name_id; } xl_ft_named_style;

FT_Error xl_ft_get_mm_var(void *font, void **output);
FT_Error xl_ft_done_mm_var(void *font, void *variation);
FT_Error xl_ft_get_var_design(FT_Face face, FT_UInt count, void **output);
FT_Error xl_ft_get_mm_blend(FT_Face face, FT_UInt count, void **output);
FT_Error xl_ft_get_var_blend(FT_Face face, FT_UInt count, void **output);
FT_Error xl_ft_get_mm_weights(FT_Face face, FT_UInt capacity, FT_UInt *count, void **output);

static inline FT_Error xl_ft_get_multi_master(FT_Face face, xl_ft_master *out)
{
    return FT_Get_Multi_Master(face, &out->native);
}

static inline xl_ft_master_info xl_ft_master_counts(const xl_ft_master *master)
{
    return (xl_ft_master_info){master->native.num_axis, master->native.num_designs};
}

static inline xl_ft_master_axis xl_ft_master_axis_at(const xl_ft_master *master, FT_UInt index)
{
    const FT_MM_Axis *axis = &master->native.axis[index];
    return (xl_ft_master_axis){axis->minimum, axis->maximum};
}

static inline xstrview xl_ft_axis_name_view(const char *name)
{
    return (xstrview){name, name ? strlen(name) : 0};
}

static inline xstrview xl_ft_master_axis_name(const xl_ft_master *master, FT_UInt index)
{
    return xl_ft_axis_name_view(master->native.axis[index].name);
}

static inline xl_ft_variation_info xl_ft_var_counts(void *data)
{
    const FT_MM_Var *var = data;
    return (xl_ft_variation_info){var->num_axis, var->num_designs, var->num_namedstyles};
}

static inline xl_ft_variation_axis xl_ft_var_axis_at(void *data, FT_UInt index)
{
    const FT_Var_Axis *axis = &((const FT_MM_Var *)data)->axis[index];
    return (xl_ft_variation_axis){axis->minimum, axis->def, axis->maximum, axis->tag, axis->strid};
}

static inline xstrview xl_ft_var_axis_name(void *data, FT_UInt index)
{
    return xl_ft_axis_name_view(((const FT_MM_Var *)data)->axis[index].name);
}

static inline FT_Error xl_ft_var_axis_flags(void *data, FT_UInt index, FT_UInt *flags)
{
    return FT_Get_Var_Axis_Flags(data, index, flags);
}

static inline xl_ft_named_style xl_ft_var_named_style(void *data, FT_UInt index)
{
    const FT_Var_Named_Style *style = &((const FT_MM_Var *)data)->namedstyle[index];
    return (xl_ft_named_style){style->strid, style->psid};
}

static inline FT_Fixed xl_ft_var_named_coordinate(void *data, FT_UInt style, FT_UInt axis)
{
    return ((const FT_MM_Var *)data)->namedstyle[style].coords[axis];
}

static inline FT_Fixed xl_ft_variation_coordinate(void *values, FT_UInt index)
{
    return ((const FT_Fixed *)values)[index];
}

static inline FT_Error xl_ft_set_mm_design(FT_Face face, FT_Long *coords, size_t count)
{
    if (count > UINT_MAX) return FT_Err_Array_Too_Large;
    return FT_Set_MM_Design_Coordinates(face, (FT_UInt)count, count ? coords : NULL);
}

static inline FT_Error xl_ft_set_var_design(FT_Face face, FT_Fixed *coords, size_t count)
{
    if (count > UINT_MAX) return FT_Err_Array_Too_Large;
    return FT_Set_Var_Design_Coordinates(face, (FT_UInt)count, count ? coords : NULL);
}

static inline FT_Error xl_ft_set_mm_blend(FT_Face face, FT_Fixed *coords, size_t count)
{
    if (count > UINT_MAX) return FT_Err_Array_Too_Large;
    return FT_Set_MM_Blend_Coordinates(face, (FT_UInt)count, count ? coords : NULL);
}

static inline FT_Error xl_ft_set_var_blend(FT_Face face, FT_Fixed *coords, size_t count)
{
    if (count > UINT_MAX) return FT_Err_Array_Too_Large;
    return FT_Set_Var_Blend_Coordinates(face, (FT_UInt)count, count ? coords : NULL);
}

static inline FT_Error xl_ft_set_mm_weights(FT_Face face, FT_Fixed *coords, size_t count)
{
    if (count > UINT_MAX) return FT_Err_Array_Too_Large;
    return FT_Set_MM_WeightVector(face, (FT_UInt)count, count ? coords : NULL);
}
