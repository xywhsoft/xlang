#pragma once

#include "freetype_outline_abi.h"
#include <__xl_runtime/xl6_foreign_callback_elements.h>
#include <stdbool.h>

typedef struct xl_ft_raster_layout {
    FT_Int width;
    FT_Int rows;
    FT_Int pitch;
    FT_Int rowBytes;
    FT_Int stride;
    FT_UInt pixelMode;
} xl_ft_raster_layout;

typedef struct xl_ft_outline_span {
    FT_Int x;
    FT_UShort len;
    FT_Byte coverage;
} xl_ft_outline_span;

XL6_FOREIGN_CONST_ELEMENTS(xl_ft_span_batch,FT_Span)

static inline bool xl_ft_span_x_is_signed(void)
{
    return _Generic(((FT_Span *)0)->x, short: true, default: false);
}

static inline int xl_ft_span_batch_read(const xl_ft_span_batch *batch, size_t index, xl_ft_outline_span *output)
{
    const FT_Span *span = xl_ft_span_batchAt(batch, index);
    if (!span) return -1;
    *output = (xl_ft_outline_span){span->x, span->len, span->coverage};
    return 0;
}

typedef void (*xl_ft_span_visitor)(FT_Int y, const FT_Span *spans, FT_Int count, void *user);

XL_FT_EXPORT FT_Error xl_ft_outline_get_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout, void *pixels);
XL_FT_EXPORT FT_Error xl_ft_outline_render_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout, void *pixels, FT_Int flags);
FT_Error xl_ft_outline_render_spans(FT_Glyph glyph, const FT_BBox *clip, FT_Int use_clip,
                                    xl_ft_span_visitor visitor, void *user);

static inline FT_Error xl_ft_outline_get_empty_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout)
{
    return xl_ft_outline_get_bitmap(glyph, layout, NULL);
}

static inline FT_Error xl_ft_outline_render_empty_bitmap(FT_Glyph glyph, xl_ft_raster_layout layout, FT_Int flags)
{
    return xl_ft_outline_render_bitmap(glyph, layout, NULL, flags);
}
