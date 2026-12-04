#pragma once

#include "freetype_binding_abi.h"
#include FT_MODULE_H
#include FT_SIZES_H

static inline void *xl_ft_active_size(FT_Face face)
{
    return face ? face->size : NULL;
}

static inline FT_Size xl_ft_size_handle(void *size)
{
    return size;
}

static inline FT_Error xl_ft_new_size(FT_Face face, void **out)
{
    FT_Size size = NULL;
    FT_Error status = FT_New_Size(face, &size);
    *out = size;
    return status;
}

static inline const FT_Size_Metrics *xl_ft_metrics_of_size(FT_Size size)
{
    return &size->metrics;
}

static inline FT_Bool xl_ft_size_is_active(FT_Size size)
{
    return size->face->size == size;
}

static inline FT_Error xl_ft_select_size(FT_Face face, FT_Int strike)
{
    if (face && !face->size && strike >= 0 && strike < face->num_fixed_sizes)
        return FT_Err_Invalid_Size_Handle;
    return FT_Select_Size(face, strike);
}

static inline FT_UInt xl_ft_truetype_engine_type(FT_Library library)
{
    return (FT_UInt)FT_Get_TrueType_Engine_Type(library);
}
