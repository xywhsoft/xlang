#include "../include/freetype_metadata_abi.h"

#include <stdint.h>
#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

API FT_Error xl_ft_glyph_name_copy(FT_Face face, FT_UInt glyph, FT_UInt capacity, void **out, size_t *size)
{
    *out = NULL;
    *size = 0;
    if (!capacity) return FT_Err_Invalid_Argument;
#if UINT_MAX > PTRDIFF_MAX
    if (capacity > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
#endif
    char *name = malloc(capacity);
    if (!name) return FT_Err_Out_Of_Memory;
    FT_Error status = xl_ft_glyph_name_into(face, glyph, name, capacity);
    if (status) {
        free(name);
        return status;
    }
    *size = strlen(name);
    if (*size) *out = name;
    else free(name);
    return FT_Err_Ok;
}

API FT_Long xl_ft_ps_value_into(FT_Face face, FT_UInt key, FT_UInt index, void *buffer, size_t capacity)
{
    if (key > PS_DICT_MAX) return -1;
    FT_Long length = (FT_Long)(capacity > LONG_MAX ? LONG_MAX : capacity);
    if (!buffer || (uintptr_t)buffer % _Alignof(max_align_t) == 0)
        return FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, buffer, length);

    /* Native scalar dictionary values are written through typed pointers. */
    FT_Long required = xl_ft_ps_value_size(face, key, index);
    if (required <= 0 || required > length) return required;
    max_align_t aligned;
    if ((size_t)required > sizeof(aligned))
        return FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, buffer, length);
    FT_Long actual = FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, &aligned, required);
    if (actual == required) memcpy(buffer, &aligned, (size_t)actual);
    return actual;
}

API FT_Error xl_ft_ps_value_copy(FT_Face face, FT_UInt key, FT_UInt index, FT_Long *required, void **out, size_t *size)
{
    *out = NULL;
    *size = 0;
    FT_Long length = xl_ft_ps_value_size(face, key, index);
    *required = length;
    if (length <= 0) return FT_Err_Ok;
#if LONG_MAX > PTRDIFF_MAX
    if (length > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
#endif
    void *value = malloc((size_t)length);
    if (!value) return FT_Err_Out_Of_Memory;
    FT_Long actual = FT_Get_PS_Font_Value(face, (PS_Dict_Keys)key, index, value, length);
    if (actual != length) {
        free(value);
        *required = actual;
        return FT_Err_Invalid_Table;
    }
    *out = value;
    *size = (size_t)length;
    return FT_Err_Ok;
}
