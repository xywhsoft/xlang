#include "../include/freetype_metrics_abi.h"
#include "freetype_svg_hooks.h"

#include <stdlib.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

API FT_Error xl_ft_svg_advance(void *owner, FT_UInt glyph, FT_Int32 flags, FT_Fixed *out)
{
    if (!owner) return FT_Err_Invalid_Face_Handle;
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(owner, &frame);
    if (status) return status;
    return xl_ft_svg_leave(&frame, FT_Get_Advance(xl_ft_face(owner), glyph, flags, out));
}

API FT_Error xl_ft_advances_into(void *owner, FT_UInt start, FT_UInt count, FT_Int32 flags,
                                 void *buffer, size_t bytes)
{
    if (!owner) return FT_Err_Invalid_Face_Handle;
    if (count && (!buffer || count > bytes / sizeof(FT_Fixed) ||
                  (uintptr_t)buffer % _Alignof(FT_Fixed) != 0))
        return FT_Err_Invalid_Argument;
    FT_Fixed empty = 0;
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(owner, &frame);
    if (status) return status;
    status = FT_Get_Advances(xl_ft_face(owner), start, count, flags, count ? buffer : &empty);
    return xl_ft_svg_leave(&frame, status);
}

API FT_Error xl_ft_advances_copy(void *owner, FT_UInt start, FT_UInt count, FT_Int32 flags, void **out)
{
    *out = NULL;
    if (!owner) return FT_Err_Invalid_Face_Handle;
    FT_UInt glyphs = (FT_UInt)xl_ft_face(owner)->num_glyphs;
    if (start >= glyphs || count > glyphs - start) return FT_Err_Invalid_Glyph_Index;
    if ((uint64_t)count * sizeof(FT_Fixed) > PTRDIFF_MAX) return FT_Err_Array_Too_Large;
    size_t bytes = (size_t)count * sizeof(FT_Fixed);
    void *data = bytes ? malloc(bytes) : NULL;
    if (bytes && !data) return FT_Err_Out_Of_Memory;
    FT_Error status = xl_ft_advances_into(owner, start, count, flags, data, bytes);
    if (status) free(data);
    else *out = data;
    return status;
}
