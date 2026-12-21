#pragma once

#include "freetype_cache_owner.h"
#include "../include/freetype_svg_abi.h"

typedef struct SvgHooks SvgHooks;
typedef struct SvgFrame {
    SvgHooks *hooks;
    struct SvgFrame *previous;
    FT_Error failure;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    FT_Bitmap detached_bitmap;
#endif
} SvgFrame;

XL_FT_INTERNAL FT_Bool xl_ft_reader_busy(void *);
XL_FT_INTERNAL SvgHooks **xl_ft_svg_hooks_storage(void *owner);
XL_FT_INTERNAL FT_Error xl_ft_svg_enter(void *owner, SvgFrame *);
XL_FT_INTERNAL FT_Error xl_ft_svg_leave(SvgFrame *, FT_Error);
XL_FT_INTERNAL void xl_ft_svg_hooks_destroy(SvgHooks *);
