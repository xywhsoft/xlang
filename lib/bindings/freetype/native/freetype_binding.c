#include "../include/freetype_binding_abi.h"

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
    unsigned char *memory;
#ifdef _WIN32
    FT_StreamRec stream;
#endif
} Font;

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
    if (font) font->error = FT_Init_FreeType(&font->library);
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

API void xl_ft_close(void *handle)
{
    Font *font = handle;
    if (!font) return;
    if (font->face) FT_Done_Face(font->face);
#ifdef _WIN32
    close_font(&font->stream);
#endif
    if (font->library) FT_Done_FreeType(font->library);
    free(font->memory);
    free(font);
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

API void *xl_ft_copy_bitmap(Font *font)
{
    const FT_Bitmap *bitmap = &font->face->glyph->bitmap;
    if (!bitmap->width || !bitmap->rows || bitmap->rows > SIZE_MAX / bitmap->width) return NULL;
    unsigned char *pixels = malloc((size_t)bitmap->width * bitmap->rows);
    if (!pixels) return NULL;
    for (unsigned int row = 0; row < bitmap->rows; ++row) {
        memcpy(pixels + (size_t)row * bitmap->width,
               bitmap->buffer + (ptrdiff_t)row * bitmap->pitch, bitmap->width);
    }
    return pixels;
}

API void xl_ft_free(void *pointer) { free(pointer); }
