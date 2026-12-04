#pragma once

#include "freetype_glyph_abi.h"

FT_Error xl_ft_library_new(void **);
FT_Library xl_ft_library_native(void *);
FT_Error xl_ft_library_open(void *, const char *, FT_Long, void **);
FT_Error xl_ft_library_open_memory(void *, const uint8_t *, size_t, FT_Long, void **);
