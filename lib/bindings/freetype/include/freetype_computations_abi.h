#pragma once

#include "freetype_glyph_abi.h"
#include FT_TRIGONOMETRY_H

static inline FT_Vector xl_ft_vector_transform(FT_Vector vector, const FT_Matrix *matrix)
{
    FT_Vector_Transform(&vector, matrix);
    return vector;
}

static inline FT_Matrix xl_ft_matrix_multiply(const FT_Matrix *left, FT_Matrix right)
{
    FT_Matrix_Multiply(left, &right);
    return right;
}

static inline FT_Error xl_ft_matrix_invert(FT_Matrix matrix, FT_Matrix *out)
{
    *out = matrix;
    return FT_Matrix_Invert(out);
}

static inline FT_Vector xl_ft_vector_unit(FT_Angle angle)
{
    FT_Vector unit;
    FT_Vector_Unit(&unit, angle);
    return unit;
}

static inline FT_Vector xl_ft_vector_rotate(FT_Vector vector, FT_Angle angle)
{
    FT_Vector_Rotate(&vector, angle);
    return vector;
}

static inline FT_Fixed xl_ft_vector_length(FT_Vector vector)
{
    return FT_Vector_Length(&vector);
}

static inline void xl_ft_vector_polarize(FT_Vector vector, FT_Fixed *length, FT_Angle *angle)
{
    FT_Vector_Polarize(&vector, length, angle);
}

static inline FT_Vector xl_ft_vector_from_polar(FT_Fixed length, FT_Angle angle)
{
    FT_Vector vector;
    FT_Vector_From_Polar(&vector, length, angle);
    return vector;
}
