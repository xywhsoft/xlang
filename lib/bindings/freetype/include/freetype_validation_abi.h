#pragma once
#include "freetype_binding_abi.h"
#include FT_OPENTYPE_VALIDATE_H
#include FT_GX_VALIDATE_H
#include FT_SYNTHESIS_H
#include FT_PFR_H
#include FT_GZIP_H
#include FT_BZIP2_H
#include FT_LZW_H

FT_Error xl_ft_compressed_open(FT_UInt codec, const uint8_t *data, size_t length, void **result);
void xl_ft_compressed_close(void *handle);
FT_ULong xl_ft_compressed_size(void *handle);
FT_ULong xl_ft_compressed_read(void *handle, FT_ULong offset, void *output, size_t length);

FT_Error xl_ft_validate(FT_Face face, FT_UInt kind, FT_UInt flags, void **result);
xbytesview xl_ft_validated_data(void *result, FT_UInt index);
FT_ULong xl_ft_validated_tag(void *result, FT_UInt index);
void xl_ft_validated_free(void *result);

FT_Error xl_ft_uncompress(FT_Face face, const uint8_t *input, size_t length,
                          void *output, size_t capacity, FT_ULong *written);
