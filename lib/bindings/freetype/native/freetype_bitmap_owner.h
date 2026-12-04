#pragma once

#include "../include/freetype_bitmap_abi.h"
#include <limits.h>

typedef struct {
    void *font;
    FT_Library library;
    FT_Bitmap bitmap;
} xl_ft_bitmap;

static inline FT_Error xl_ft_copy_bitmap_source(FT_Library library, const FT_Bitmap *source, FT_Bitmap *target)
{
    if (source->pitch == INT_MIN) return FT_Err_Invalid_Argument;
    if (source->buffer && !source->rows) {
        *target = *source;
        target->buffer = NULL;
        return FT_Err_Ok;
    }
    return FT_Bitmap_Copy(library, source, target);
}
