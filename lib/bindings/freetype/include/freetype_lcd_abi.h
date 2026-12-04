#pragma once

#include "freetype_library_abi.h"
#include FT_LCD_FILTER_H

typedef struct {
    FT_LcdFiveTapFilter taps;
} xl_ft_lcd_weights;

static inline FT_Error xl_ft_lcd_set_filter(FT_Library library, FT_Int filter)
{
    return FT_Library_SetLcdFilter(library, (FT_LcdFilter)filter);
}

static inline FT_Error xl_ft_lcd_set_weights(FT_Library library, xl_ft_lcd_weights weights)
{
    return FT_Library_SetLcdFilterWeights(library, weights.taps);
}

static inline FT_Error xl_ft_lcd_set_geometry(FT_Library library, FT_Vector red, FT_Vector green, FT_Vector blue)
{
    FT_Vector subpixels[3] = {red, green, blue};
    return FT_Library_SetLcdGeometry(library, subpixels);
}
