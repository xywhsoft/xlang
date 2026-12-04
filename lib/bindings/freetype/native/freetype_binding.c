#include "../include/freetype_glyph_abi.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define API __declspec(dllexport)
#else
#define API __attribute__((visibility("default")))
#endif

typedef struct {
    FT_Library library;
    FT_Face face;
    FT_Error error;
    size_t references;
    unsigned char *memory;
#ifdef _WIN32
    FT_StreamRec stream;
#endif
} Font;

typedef struct {
    Font *font;
    FT_Glyph glyph;
} GlyphImage;

#ifdef _WIN32
static unsigned long read_font(FT_Stream stream, unsigned long offset,
                               unsigned char *destination, unsigned long count)
{
    FILE *file = stream->descriptor.pointer;
    if (offset > stream->size || _fseeki64(file, offset, SEEK_SET)) {
        return count ? 0 : 1;
    }
    return count ? (unsigned long)fread(destination, 1, count, file) : 0;
}

static void close_font(FT_Stream stream)
{
    if (stream->descriptor.pointer) fclose(stream->descriptor.pointer);
    stream->descriptor.pointer = NULL;
}

static FT_Error open_font(Font *font, const char *path, long index)
{
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!count) return FT_Err_Cannot_Open_Resource;
    wchar_t *wide = malloc((size_t)count * sizeof(*wide));
    if (!wide) return FT_Err_Out_Of_Memory;
    FILE *file = NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, count)) {
        file = _wfopen(wide, L"rb");
    }
    free(wide);
    if (!file) return FT_Err_Cannot_Open_Resource;
    int seek_error = _fseeki64(file, 0, SEEK_END);
    int64_t length = seek_error ? -1 : _ftelli64(file);
    if (length < 0 || (uint64_t)length > ULONG_MAX) {
        fclose(file);
        return FT_Err_Cannot_Open_Resource;
    }
    font->stream.size = (unsigned long)length;
    font->stream.descriptor.pointer = file;
    font->stream.read = read_font;
    font->stream.close = close_font;
    FT_Open_Args args = {0};
    args.flags = FT_OPEN_STREAM;
    args.stream = &font->stream;
    return FT_Open_Face(font->library, &args, index, &font->face);
}
#endif

static Font *make_font(void)
{
    Font *font = calloc(1, sizeof(*font));
    if (font) {
        font->references = 1;
        font->error = FT_Init_FreeType(&font->library);
    }
    return font;
}

API void *xl_ft_open(const char *path, long index)
{
    Font *font = make_font();
    if (!font) return NULL;
    if (!font->error) {
#ifdef _WIN32
        font->error = open_font(font, path, index);
#else
        font->error = FT_New_Face(font->library, path, index, &font->face);
#endif
    }
    return font;
}

API void *xl_ft_open_memory(const uint8_t *data, size_t size, FT_Long index)
{
    Font *font = make_font();
    if (!font || font->error) return font;
    if (!data || !size || size > LONG_MAX) {
        font->error = FT_Err_Invalid_Argument;
        return font;
    }
    font->memory = malloc(size);
    if (!font->memory) {
        font->error = FT_Err_Out_Of_Memory;
        return font;
    }
    memcpy(font->memory, data, size);
    font->error = FT_New_Memory_Face(font->library, font->memory, (FT_Long)size, index, &font->face);
    return font;
}

static void release_font(Font *font)
{
    if (--font->references != 0) return;
    if (font->library) FT_Done_FreeType(font->library);
    free(font);
}

API void xl_ft_close(void *handle)
{
    Font *font = handle;
    if (!font) return;
    if (font->face) FT_Done_Face(font->face);
#ifdef _WIN32
    close_font(&font->stream);
#endif
    free(font->memory);
    font->memory = NULL;
    font->face = NULL;
    release_font(font);
}

API int xl_ft_error(void *handle)
{
    Font *font = handle;
    return font ? font->error : FT_Err_Out_Of_Memory;
}
API const char *xl_ft_family(Font *font) { return font->face->family_name; }
API unsigned int xl_ft_glyph_index(Font *font, unsigned int value)
{
    return FT_Get_Char_Index(font->face, value);
}

API FT_Face xl_ft_face(void *handle) { return ((Font *)handle)->face; }

API FT_CharMap xl_ft_charmap_at(FT_Face face, FT_Int index)
{
    if (index < 0 || index >= face->num_charmaps) return NULL;
    return face->charmaps[index];
}

API FT_CharMap xl_ft_active_charmap(FT_Face face) { return face->charmap; }

API const FT_Bitmap_Size *xl_ft_strike_at(FT_Face face, FT_Int index)
{
    if (index < 0 || index >= face->num_fixed_sizes) return NULL;
    return &face->available_sizes[index];
}

API const FT_BBox *xl_ft_face_bbox(FT_Face face) { return &face->bbox; }
API const FT_Glyph_Metrics *xl_ft_glyph_metrics(FT_Face face) { return &face->glyph->metrics; }
API const FT_Size_Metrics *xl_ft_size_metrics(FT_Face face) { return &face->size->metrics; }

static xstrview optional_name(const char *name)
{
    return (xstrview){name, name ? strlen(name) : 0};
}

API xstrview xl_ft_family_name(FT_Face face) { return optional_name(face->family_name); }
API xstrview xl_ft_style_name(FT_Face face) { return optional_name(face->style_name); }

API FT_Error xl_ft_set_charmap_at(FT_Face face, FT_Int index)
{
    return FT_Set_Charmap(face, xl_ft_charmap_at(face, index));
}

API void xl_ft_first_char(FT_Face face, FT_ULong *code, FT_UInt *glyph)
{
    *code = FT_Get_First_Char(face, glyph);
}

API void xl_ft_next_char(FT_Face face, FT_ULong previous, FT_ULong *code, FT_UInt *glyph)
{
    *code = FT_Get_Next_Char(face, previous, glyph);
}

API FT_Error xl_ft_request_size(FT_Face face, FT_Int type, FT_Long width, FT_Long height,
                                FT_UInt horizontal_resolution, FT_UInt vertical_resolution)
{
    if (type < FT_SIZE_REQUEST_TYPE_NOMINAL || type >= FT_SIZE_REQUEST_TYPE_MAX) return FT_Err_Invalid_Argument;
    FT_Size_RequestRec request = { (FT_Size_Request_Type)type, width, height,
                                  horizontal_resolution, vertical_resolution };
    return FT_Request_Size(face, &request);
}

API FT_Error xl_ft_kerning(FT_Face face, FT_UInt left, FT_UInt right, FT_UInt mode, FT_Pos *x, FT_Pos *y)
{
    FT_Vector distance = {0};
    FT_Error status = FT_Get_Kerning(face, left, right, mode, &distance);
    *x = distance.x;
    *y = distance.y;
    return status;
}

API int xl_ft_set_pixels(Font *font, unsigned int width, unsigned int height)
{
    return FT_Set_Pixel_Sizes(font->face, width, height);
}

API int xl_ft_render(Font *font, unsigned int value)
{
    int status = FT_Load_Char(font->face, value, FT_LOAD_RENDER);
    if (status) return status;
    const FT_Bitmap *bitmap = &font->face->glyph->bitmap;
    if (bitmap->width && bitmap->rows && bitmap->pixel_mode != FT_PIXEL_MODE_GRAY) {
        return FT_Err_Invalid_Glyph_Format;
    }
    return 0;
}

API unsigned int xl_ft_width(Font *font) { return font->face->glyph->bitmap.width; }
API unsigned int xl_ft_rows(Font *font) { return font->face->glyph->bitmap.rows; }
API int xl_ft_left(Font *font) { return font->face->glyph->bitmap_left; }
API int xl_ft_top(Font *font) { return font->face->glyph->bitmap_top; }
API int64_t xl_ft_advance(Font *font) { return font->face->glyph->advance.x; }

static FT_Error bitmap_size(const FT_Bitmap *bitmap, size_t *pitch, size_t *length)
{
    *pitch = bitmap->pitch < 0 ? (size_t)-(int64_t)bitmap->pitch : (size_t)bitmap->pitch;
    *length = 0;
    if (!*pitch || !bitmap->rows) return FT_Err_Ok;
    if (!bitmap->buffer) return FT_Err_Invalid_Argument;
    if (bitmap->rows > PTRDIFF_MAX / *pitch) return FT_Err_Array_Too_Large;
    *length = *pitch * bitmap->rows;
    return FT_Err_Ok;
}

API void *xl_ft_copy_bitmap(Font *font)
{
    const FT_Bitmap *bitmap = &font->face->glyph->bitmap;
    size_t pitch, length;
    if (bitmap_size(bitmap, &pitch, &length) || !length || !bitmap->width || pitch < bitmap->width) return NULL;
    unsigned char *pixels = malloc((size_t)bitmap->width * bitmap->rows);
    if (!pixels) return NULL;
    for (unsigned int row = 0; row < bitmap->rows; ++row) {
        size_t from = bitmap->pitch < 0 ? bitmap->rows - 1 - row : row;
        memcpy(pixels + (size_t)row * bitmap->width,
               bitmap->buffer + from * pitch, bitmap->width);
    }
    return pixels;
}

API void xl_ft_free(void *pointer) { free(pointer); }

API FT_GlyphSlot xl_ft_slot(FT_Face face) { return face->glyph; }

API const FT_Bitmap *xl_ft_slot_bitmap(FT_GlyphSlot slot)
{
    return slot->format == FT_GLYPH_FORMAT_BITMAP ? &slot->bitmap : NULL;
}

API FT_Error xl_ft_bitmap_bytes(const FT_Bitmap *bitmap, void **buffer, size_t *length)
{
    size_t pitch, size;
    *buffer = NULL;
    *length = 0;
    FT_Error status = bitmap_size(bitmap, &pitch, &size);
    if (status || !size) return status;
    void *pixels = malloc(size);
    if (!pixels) return FT_Err_Out_Of_Memory;
    memcpy(pixels, bitmap->buffer, size);
    *buffer = pixels;
    *length = size;
    return FT_Err_Ok;
}

static GlyphImage *reserve_glyph(Font *font)
{
    if (font->references == SIZE_MAX) return NULL;
    GlyphImage *image = calloc(1, sizeof(*image));
    if (image) image->font = font;
    return image;
}

static FT_Error publish_glyph(GlyphImage *image, FT_Error status, void **output)
{
    if (status) {
        free(image);
        return status;
    }
    ++image->font->references;
    *output = image;
    return FT_Err_Ok;
}

API FT_Error xl_ft_get_glyph(void *handle, void **output)
{
    Font *font = handle;
    *output = NULL;
    GlyphImage *image = reserve_glyph(font);
    if (!image) return FT_Err_Out_Of_Memory;
    return publish_glyph(image, FT_Get_Glyph(font->face->glyph, &image->glyph), output);
}

API FT_Error xl_ft_new_glyph(void *handle, FT_UInt format, void **output)
{
    Font *font = handle;
    *output = NULL;
    GlyphImage *image = reserve_glyph(font);
    if (!image) return FT_Err_Out_Of_Memory;
    return publish_glyph(image, FT_New_Glyph(font->library, (FT_Glyph_Format)format, &image->glyph), output);
}

API FT_Error xl_ft_copy_glyph(void *handle, void **output)
{
    GlyphImage *source = handle;
    *output = NULL;
    GlyphImage *image = reserve_glyph(source->font);
    if (!image) return FT_Err_Out_Of_Memory;
    return publish_glyph(image, FT_Glyph_Copy(source->glyph, &image->glyph), output);
}

API void xl_ft_done_glyph(void *handle)
{
    GlyphImage *image = handle;
    if (!image) return;
    FT_Done_Glyph(image->glyph);
    release_font(image->font);
    free(image);
}

API FT_Glyph xl_ft_glyph(void *handle) { return ((GlyphImage *)handle)->glyph; }

API FT_BitmapGlyph xl_ft_bitmap_glyph(void *handle)
{
    FT_Glyph glyph = xl_ft_glyph(handle);
    return glyph->format == FT_GLYPH_FORMAT_BITMAP ? (FT_BitmapGlyph)glyph : NULL;
}

API const FT_Bitmap *xl_ft_bitmap_image(FT_BitmapGlyph image) { return &image->bitmap; }

static FT_Error render_glyph(FT_Glyph *glyph, FT_UInt mode, FT_Pos x, FT_Pos y)
{
    if (mode >= FT_RENDER_MODE_MAX || x == LONG_MIN || y == LONG_MIN) return FT_Err_Invalid_Argument;
    FT_Vector origin = { x, y };
    return FT_Glyph_To_Bitmap(glyph, (FT_Render_Mode)mode, x || y ? &origin : NULL, 0);
}

API FT_Error xl_ft_glyph_convert(void *handle, FT_UInt mode, FT_Pos x, FT_Pos y)
{
    GlyphImage *image = handle;
    FT_Glyph old = image->glyph;
    FT_Error status = render_glyph(&image->glyph, mode, x, y);
    if (!status && old != image->glyph) FT_Done_Glyph(old);
    return status;
}

API FT_Error xl_ft_glyph_to_bitmap(void *handle, FT_UInt mode, FT_Pos x, FT_Pos y, void **output)
{
    GlyphImage *source = handle;
    *output = NULL;
    GlyphImage *image = reserve_glyph(source->font);
    if (!image) return FT_Err_Out_Of_Memory;
    image->glyph = source->glyph;
    FT_Error status = render_glyph(&image->glyph, mode, x, y);
    if (!status && image->glyph == source->glyph) status = FT_Glyph_Copy(source->glyph, &image->glyph);
    return publish_glyph(image, status, output);
}
