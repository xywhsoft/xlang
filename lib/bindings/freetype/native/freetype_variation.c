#include "../include/freetype_variation_abi.h"

#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef FT_Error (*ReadDesign)(FT_Face, FT_UInt, FT_Fixed *);

static FT_Error allocate_coordinates(FT_UInt count, FT_Fixed **coordinates)
{
    *coordinates = NULL;
    if (!count) return FT_Err_Ok;
    if ((uint64_t)count * sizeof(**coordinates) > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
    *coordinates = calloc(count, sizeof(**coordinates));
    return *coordinates ? FT_Err_Ok : FT_Err_Out_Of_Memory;
}

static FT_Error read_coordinates(ReadDesign read, FT_Face face, FT_UInt count, void **output)
{
    *output = NULL;
    FT_Fixed *coordinates;
    FT_Error status = allocate_coordinates(count, &coordinates);
    if (status) return status;
    FT_Fixed empty = 0;
    status = read(face, count, count ? coordinates : &empty);
    if (status) free(coordinates);
    else *output = coordinates;
    return status;
}

API FT_Error xl_ft_get_var_design(FT_Face face, FT_UInt count, void **output)
{
    return read_coordinates(FT_Get_Var_Design_Coordinates, face, count, output);
}

API FT_Error xl_ft_get_mm_blend(FT_Face face, FT_UInt count, void **output)
{
    return read_coordinates(FT_Get_MM_Blend_Coordinates, face, count, output);
}

API FT_Error xl_ft_get_var_blend(FT_Face face, FT_UInt count, void **output)
{
    return read_coordinates(FT_Get_Var_Blend_Coordinates, face, count, output);
}

API FT_Error xl_ft_get_mm_weights(FT_Face face, FT_UInt capacity, FT_UInt *count, void **output)
{
    *output = NULL;
    *count = capacity;
    FT_Fixed *coordinates;
    FT_Error status = allocate_coordinates(capacity, &coordinates);
    if (status) return status;
    FT_Fixed empty = 0;
    status = FT_Get_MM_WeightVector(face, count, capacity ? coordinates : &empty);
    if (status) free(coordinates);
    else *output = coordinates;
    return status;
}
