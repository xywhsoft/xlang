#include "freetype_bitmap_owner.h"

#include <string.h>

#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

static unsigned int pixel_bits(FT_Byte pixel_mode)
{
    static const unsigned char bits[] = {0, 1, 8, 2, 4, 8, 8, 32};
    return pixel_mode < sizeof(bits) ? bits[pixel_mode] : 0;
}

static size_t bitmap_pitch(const FT_Bitmap *bitmap)
{
    return bitmap->pitch < 0 ? (size_t)-(int64_t)bitmap->pitch : (size_t)bitmap->pitch;
}

static FT_Error bitmap_storage(const FT_Bitmap *bitmap, size_t *size)
{
    *size = 0;
    if (bitmap->pitch == INT_MIN || bitmap->pixel_mode >= FT_PIXEL_MODE_MAX)
        return FT_Err_Invalid_Argument;
    size_t pitch = bitmap_pitch(bitmap);
    if (bitmap->width && bitmap->rows) {
        const unsigned int bits = pixel_bits(bitmap->pixel_mode);
        if (!bits || ((uint64_t)bitmap->width * bits + 7) / 8 > pitch)
            return FT_Err_Invalid_Argument;
    }
    if (pitch && bitmap->rows > PTRDIFF_MAX / pitch) return FT_Err_Array_Too_Large;
    *size = pitch * bitmap->rows;
    if (*size && !bitmap->buffer) return FT_Err_Invalid_Argument;
    return FT_Err_Ok;
}

static FT_Error replace_bitmap(FT_Library library, FT_Bitmap *target, FT_Bitmap *candidate, FT_Error status)
{
    if (status) {
        FT_Bitmap_Done(library, candidate);
        return status;
    }
    FT_Bitmap_Done(library, target);
    *target = *candidate;
    return FT_Err_Ok;
}

API FT_Error xl_ft_bitmap_reset(void *handle)
{
    xl_ft_bitmap *image = handle;
    return FT_Bitmap_Done(image->library, &image->bitmap);
}

API FT_Error xl_ft_bitmap_flow(void *handle, FT_Bool bottom_up)
{
    xl_ft_bitmap *image = handle;
    FT_Bitmap *bitmap = &image->bitmap;
    if (bitmap->pixel_mode != FT_PIXEL_MODE_NONE || bitmap->width || bitmap->rows || bitmap->buffer)
        return FT_Err_Invalid_Argument;
    bitmap->pitch = bottom_up ? -1 : 1;
    return FT_Err_Ok;
}

API FT_Error xl_ft_bitmap_replace(void *handle, const xl_ft_bitmap_layout *layout,
                                  const uint8_t *bytes, size_t size)
{
    xl_ft_bitmap *image = handle;
    FT_Bitmap source = {
        .rows = layout->rows, .width = layout->width, .pitch = layout->pitch,
        .buffer = (FT_Byte *)bytes, .num_grays = layout->num_grays,
        .pixel_mode = layout->pixel_mode, .palette_mode = layout->palette_mode
    };
    size_t required;
    FT_Error status = bitmap_storage(&source, &required);
    if (status) return status;
    if (required != size) return FT_Err_Invalid_Argument;
    if (!size) source.buffer = NULL;
    FT_Bitmap candidate;
    FT_Bitmap_Init(&candidate);
    status = xl_ft_copy_bitmap_source(image->library, &source, &candidate);
    return replace_bitmap(image->library, &image->bitmap, &candidate, status);
}

API FT_Error xl_ft_bitmap_copy_to(void *source_handle, void *target_handle)
{
    const xl_ft_bitmap *source = source_handle;
    xl_ft_bitmap *target = target_handle;
    if (source == target) return FT_Err_Ok;
    FT_Bitmap candidate;
    FT_Bitmap_Init(&candidate);
    candidate.pitch = target->bitmap.pitch;
    FT_Error status = xl_ft_copy_bitmap_source(target->library, &source->bitmap, &candidate);
    return replace_bitmap(target->library, &target->bitmap, &candidate, status);
}

static FT_Error convert_bitmap(FT_Library library, const FT_Bitmap *source, FT_Bitmap *target, FT_Int alignment)
{
    if (!pixel_bits(source->pixel_mode)) return FT_Err_Invalid_Argument;
    size_t storage;
    FT_Error status = bitmap_storage(source, &storage);
    if (status) return status;
    int64_t step = alignment < 0 ? -(int64_t)alignment : alignment;
    int64_t width = source->width;
    if (step) width = ((width + step - 1) / step) * step;
    if (width > INT_MAX || (width && source->rows > INT_MAX / width) || storage > INT_MAX)
        return FT_Err_Array_Too_Large;
    if (!source->width || !source->rows) {
        /* The C routine advances row pointers even when an empty image has no storage. */
        int bottom_up = target->pitch == 0 ? source->pitch < 0 : target->pitch < 0;
        target->width = source->width;
        target->rows = source->rows;
        target->pitch = bottom_up ? -(FT_Int)width : (FT_Int)width;
        target->pixel_mode = FT_PIXEL_MODE_GRAY;
        target->num_grays = source->pixel_mode == FT_PIXEL_MODE_BGRA ? 256 : 1U << pixel_bits(source->pixel_mode);
        return FT_Err_Ok;
    }
    status = FT_Bitmap_Convert(library, source, target, alignment);
    if (!status && width > target->width) {
        /* FreeType leaves converted row padding uninitialized. */
        for (FT_UInt row = 0; row < target->rows; ++row)
            memset(target->buffer + row * (size_t)width + target->width, 0, (size_t)width - target->width);
    }
    return status;
}

API FT_Error xl_ft_bitmap_convert_to(void *source_handle, void *target_handle, FT_Int alignment)
{
    const xl_ft_bitmap *source = source_handle;
    xl_ft_bitmap *target = target_handle;
    if (source == target) return FT_Err_Invalid_Argument;
    FT_Bitmap candidate;
    FT_Bitmap_Init(&candidate);
    candidate.pitch = target->bitmap.pitch;
    FT_Error status = convert_bitmap(target->library, &source->bitmap, &candidate, alignment);
    return replace_bitmap(target->library, &target->bitmap, &candidate, status);
}

static FT_Error embolden_bitmap(FT_Library library, FT_Bitmap *bitmap, FT_Pos x, FT_Pos y)
{
    if (!bitmap->buffer || x < INT_MIN || x > INT_MAX - 32 || y < INT_MIN || y > INT_MAX - 32)
        return FT_Err_Invalid_Argument;
    const int x_pixels = ((int)x + 32) >> 6;
    const int y_pixels = ((int)y + 32) >> 6;
    if (x_pixels < 0 || y_pixels < 0) return FT_Err_Invalid_Argument;
    if ((x_pixels == 0 && y_pixels == 0) || bitmap->pixel_mode == FT_PIXEL_MODE_BGRA) return FT_Err_Ok;
    unsigned int bits = pixel_bits(bitmap->pixel_mode);
    if (!bits) return FT_Err_Invalid_Glyph_Format;
    size_t storage;
    FT_Error status = bitmap_storage(bitmap, &storage);
    if (status) return status;
    FT_UInt add_x = (FT_UInt)x_pixels, add_y = (FT_UInt)y_pixels;
    if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO && add_x > 8) add_x = 8;
    if (bitmap->pixel_mode == FT_PIXEL_MODE_LCD) add_x *= 3;
    if (bitmap->pixel_mode == FT_PIXEL_MODE_LCD_V) add_y *= 3;
    const int packed_gray = bitmap->pixel_mode == FT_PIXEL_MODE_GRAY2 || bitmap->pixel_mode == FT_PIXEL_MODE_GRAY4;
    if (packed_gray) bits = 8;
    uint64_t bit_width = ((uint64_t)bitmap->width + add_x) * bits;
    uint64_t rows = (uint64_t)bitmap->rows + add_y;
    uint64_t pitch = (bit_width + 7) / 8;
    if (bit_width > UINT_MAX || bitmap_pitch(bitmap) > UINT_MAX / 8 || storage > INT_MAX ||
        (pitch && rows > INT_MAX / pitch)) return FT_Err_Array_Too_Large;

    if (!packed_gray) return FT_Bitmap_Embolden(library, bitmap, x, y);
    FT_Bitmap candidate;
    FT_Bitmap_Init(&candidate);
    status = convert_bitmap(library, bitmap, &candidate, 1);
    if (!status) status = FT_Bitmap_Embolden(library, &candidate, x, y);
    return replace_bitmap(library, bitmap, &candidate, status);
}

API FT_Error xl_ft_bitmap_embolden(void *handle, FT_Pos x, FT_Pos y)
{
    xl_ft_bitmap *image = handle;
    return embolden_bitmap(image->library, &image->bitmap, x, y);
}

API FT_Error xl_ft_slot_embolden(FT_GlyphSlot slot, FT_Pos x, FT_Pos y)
{
    if (slot->format != FT_GLYPH_FORMAT_BITMAP) return FT_Err_Invalid_Glyph_Format;
    FT_Error status = FT_GlyphSlot_Own_Bitmap(slot);
    return status ? status : embolden_bitmap(slot->library, &slot->bitmap, x, y);
}

static int64_t pixel_floor(FT_Pos value)
{
    return (int64_t)value / 64 - (value % 64 < 0);
}

static FT_Error blend_extent(const FT_Bitmap *source, FT_Vector from, const FT_Bitmap *target, FT_Vector to)
{
    int64_t left = pixel_floor(from.x), top = pixel_floor(from.y);
    int64_t right = left + source->width, bottom = top - source->rows;
    if (target->width && target->rows) {
        const int64_t x = pixel_floor(to.x), y = pixel_floor(to.y);
        if (x < left) left = x;
        if (y > top) top = y;
        if (x + target->width > right) right = x + target->width;
        if (y - target->rows < bottom) bottom = y - target->rows;
    }
    uint64_t width = (uint64_t)(right - left), rows = (uint64_t)(top - bottom);
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    /* Older FreeType computes offsets and extents in signed 26.6 units. */
    if (right > LONG_MAX / 64 || bottom < LONG_MIN / 64 ||
        width > LONG_MAX / 64 || rows > LONG_MAX / 64 ||
        width > UINT_MAX / 64 || rows > UINT_MAX / 64) return FT_Err_Invalid_Argument;
#endif
    if (width > INT_MAX / 4 || rows > INT_MAX / (width * 4)) return FT_Err_Array_Too_Large;
    return FT_Err_Ok;
}

static FT_Error packed_bgra(FT_Library library, const FT_Bitmap *source, FT_Bitmap *packed)
{
    packed->pitch = 1;
    FT_Error status = xl_ft_copy_bitmap_source(library, source, packed);
    if (status) return status;
    const size_t width = (size_t)packed->width * 4;
    const size_t stride = (size_t)packed->pitch;
    if (width != stride) {
        for (FT_UInt row = 1; row < packed->rows; ++row)
            memmove(packed->buffer + row * width, packed->buffer + row * stride, width);
        packed->pitch = (FT_Int)width;
    }
    return FT_Err_Ok;
}

static FT_Byte *logical_row(const FT_Bitmap *bitmap, FT_UInt row)
{
    if (bitmap->pitch < 0) row = bitmap->rows - 1 - row;
    return bitmap->buffer + row * bitmap_pitch(bitmap);
}

static void flip_packed_bitmap(FT_Bitmap *bitmap)
{
    const size_t pitch = bitmap_pitch(bitmap);
    for (FT_UInt row = 0; row < bitmap->rows / 2; ++row) {
        FT_Byte *a = logical_row(bitmap, row), *b = logical_row(bitmap, bitmap->rows - 1 - row);
        for (size_t i = 0; i < pitch; ++i) {
            FT_Byte value = a[i];
            a[i] = b[i];
            b[i] = value;
        }
    }
    bitmap->pitch = -bitmap->pitch;
}

API FT_Error xl_ft_bitmap_blend_to(void *source_handle, void *target_handle, FT_Vector source_offset,
                                   FT_Vector target_offset, FT_Color color, FT_Vector *result_offset)
{
    const xl_ft_bitmap *source = source_handle;
    xl_ft_bitmap *target = target_handle;
    const FT_Bitmap *mask = &source->bitmap;
    FT_Bitmap *destination = &target->bitmap;
    const FT_Library library = target->library;
    *result_offset = target_offset;
    const int initialized_empty = destination->pixel_mode == FT_PIXEL_MODE_NONE;
    if (source == target ||
        (!initialized_empty && (destination->pixel_mode != FT_PIXEL_MODE_BGRA || !destination->buffer)))
        return FT_Err_Invalid_Argument;
    if (mask->pixel_mode == FT_PIXEL_MODE_NONE) return FT_Err_Ok;
    if (!initialized_empty && (mask->pitch < 0) != (destination->pitch < 0)) return FT_Err_Invalid_Argument;
    if (!mask->width || !mask->rows) return FT_Err_Ok;
    FT_Error status = blend_extent(mask, source_offset, destination, target_offset);
    if (status) return status;
    size_t storage;
    status = bitmap_storage(mask, &storage);
    if (status) return status;
    if (storage > INT_MAX) return FT_Err_Array_Too_Large;

    FT_Bitmap positive_mask, candidate;
    FT_Bitmap_Init(&positive_mask);
    FT_Bitmap_Init(&candidate);
    const int empty = initialized_empty || !destination->width || !destination->rows;
    const int bottom_up = destination->pitch == 0 ? mask->pitch < 0 : destination->pitch < 0;
    const int staged = empty || bottom_up || bitmap_pitch(destination) != (uint64_t)destination->width * 4;
    if (mask->pixel_mode != FT_PIXEL_MODE_GRAY) {
        positive_mask.pitch = 1;
        status = convert_bitmap(library, mask, &positive_mask, 1);
        mask = &positive_mask;
    } else if (mask->pitch < 0) {
        positive_mask.pitch = 1;
        status = xl_ft_copy_bitmap_source(library, mask, &positive_mask);
        mask = &positive_mask;
    }
    if (!status && staged && !empty) status = packed_bgra(library, destination, &candidate);
    if (!status)
        status = FT_Bitmap_Blend(library, mask, source_offset, staged ? &candidate : destination, &target_offset, color);
    FT_Bitmap_Done(library, &positive_mask);
    if (!status) *result_offset = target_offset;
    if (!staged) return status;
    if (!status && !empty && candidate.width == destination->width && candidate.rows == destination->rows) {
        for (FT_UInt row = 0; row < candidate.rows; ++row)
            memcpy(logical_row(destination, row), logical_row(&candidate, row), (size_t)candidate.pitch);
        FT_Bitmap_Done(library, &candidate);
        return FT_Err_Ok;
    }
    if (!status && bottom_up) flip_packed_bitmap(&candidate);
    return replace_bitmap(library, destination, &candidate, status);
}
