#pragma once

#include "../include/freetype_cache_abi.h"

#if defined(__GNUC__) && !defined(_WIN32)
#define XL_FT_INTERNAL __attribute__((visibility("hidden")))
#else
#define XL_FT_INTERNAL
#endif

XL_FT_INTERNAL FT_Error xl_ft_new_library_owner(void **owner, FT_Library *library);
XL_FT_INTERNAL FT_Error xl_ft_share_library_owner(void *owner, FT_Library *library);
XL_FT_INTERNAL FT_Error xl_ft_copy_library_glyph(void *owner, FT_Glyph glyph, void **output);
