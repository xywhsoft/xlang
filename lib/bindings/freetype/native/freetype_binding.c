#include "../include/freetype_stroker_abi.h"
#include "../include/freetype_variation_abi.h"
#include "../include/freetype_library_abi.h"
#include "../include/freetype_attachment_abi.h"
#include "freetype_bitmap_owner.h"
#include "freetype_cache_owner.h"
#include "freetype_svg_hooks.h"

#include FT_PARAMETER_TAGS_H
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

#include "freetype_budget.h"
#include "freetype_read_request.h"

typedef struct FontReader FontReader;
typedef struct IncrementalSource IncrementalSource;
typedef struct Font Font;
struct Font {
    FT_Library library;
    Font *library_owner;
    BudgetUse *budget;
    SvgHooks *svg_hooks;
    FontReader *reader;
    IncrementalSource *incremental;
    FT_Bool in_reader;
    FT_Face face;
    FT_Error error;
    size_t references;
    unsigned char *memory;
#ifdef _WIN32
    FT_StreamRec stream;
#endif
};

typedef struct {
    Font *font;
    FT_Glyph glyph;
} GlyphImage;

typedef enum { PATH_READY, PATH_OPEN, PATH_FAILED } StrokerState;

typedef struct {
    Font *font;
    FT_Stroker native;
    StrokerState path;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    FT_Vector end;
    FT_Bool has_segment;
#endif
} Stroker;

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

static FT_Error open_file_stream(FT_Stream stream, const char *path)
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
    *stream = (FT_StreamRec){.size = (FT_ULong)length, .descriptor.pointer = file,
                             .read = read_font, .close = close_font};
    return FT_Err_Ok;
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

#include "freetype_incremental.h"

/* These three open parameters carry no data. FreeType consumes the list
 * during FT_Open_Face, including when opening a lazily read stream. */
enum {
    IGNORE_FAMILY = 1, IGNORE_STYLE = 2, IGNORE_SBIX = 4,
    OPEN_OPTIONS = IGNORE_FAMILY | IGNORE_STYLE | IGNORE_SBIX
};

static FT_Error open_face_args(Font *font, FT_Open_Args args, FT_Long index, FT_UInt options)
{
    FT_Parameter params[4];
    if (font->incremental)
        params[args.num_params++] = (FT_Parameter){FT_PARAM_TAG_INCREMENTAL, &font->incremental->interface_record};
    if (options & IGNORE_FAMILY)
        params[args.num_params++] = (FT_Parameter){FT_PARAM_TAG_IGNORE_TYPOGRAPHIC_FAMILY, NULL};
    if (options & IGNORE_STYLE)
        params[args.num_params++] = (FT_Parameter){FT_PARAM_TAG_IGNORE_TYPOGRAPHIC_SUBFAMILY, NULL};
    if (options & IGNORE_SBIX)
        params[args.num_params++] = (FT_Parameter){FT_PARAM_TAG_IGNORE_SBIX, NULL};
    if (args.num_params) {
        args.flags |= FT_OPEN_PARAMS;
        args.params = params;
    }
    return FT_Open_Face(font->library, &args, index, &font->face);
}

static FT_Error open_font_path(Font *font, const char *path, FT_Long index, FT_UInt options)
{
    if (!path || (options & ~OPEN_OPTIONS)) return FT_Err_Invalid_Argument;
#ifdef _WIN32
    FT_Error status = open_file_stream(&font->stream, path);
    if (status) return status;
    FT_Open_Args args = {.flags = FT_OPEN_STREAM, .stream = &font->stream};
#else
    if (!options && !font->incremental) return FT_New_Face(font->library, path, index, &font->face);
    FT_Open_Args args = {.flags = FT_OPEN_PATHNAME, .pathname = (FT_String *)path};
#endif
    return open_face_args(font, args, index, options);
}

API FT_Error xl_ft_attach_file(FT_Face face, const char *path)
{
#ifdef _WIN32
    if (!path) return FT_Err_Invalid_Argument;
    if (!face) return FT_Err_Invalid_Face_Handle;
    FT_StreamRec stream;
    FT_Error status = open_file_stream(&stream, path);
    if (status) return status;
    FT_Open_Args args = {.flags = FT_OPEN_STREAM, .stream = &stream};
    status = FT_Attach_Stream(face, &args);
    close_font(&stream);
    return status;
#else
    return FT_Attach_File(face, path);
#endif
}

static FT_Error open_font_memory(Font *font, const uint8_t *data, size_t size, FT_Long index, FT_UInt options)
{
    if (!data || !size || size > LONG_MAX || (options & ~OPEN_OPTIONS)) return FT_Err_Invalid_Argument;
    font->memory = malloc(size);
    if (!font->memory) return FT_Err_Out_Of_Memory;
    memcpy(font->memory, data, size);
    if (!options && !font->incremental)
        return FT_New_Memory_Face(font->library, font->memory, (FT_Long)size, index, &font->face);
    FT_Open_Args args = {.flags = FT_OPEN_MEMORY, .memory_base = font->memory,
                         .memory_size = (FT_Long)size};
    return open_face_args(font, args, index, options);
}

API void *xl_ft_open(const char *path, FT_Long index)
{
    Font *font = make_font();
    if (font && !font->error) font->error = open_font_path(font, path, index, 0);
    return font;
}

API void *xl_ft_open_memory(const uint8_t *data, size_t size, FT_Long index)
{
    Font *font = make_font();
    if (font && !font->error) font->error = open_font_memory(font, data, size, index, 0);
    return font;
}

static void release_font(Font *font)
{
    if (--font->references != 0) return;
    if (font->library_owner) release_font(font->library_owner);
    else {
        if (font->budget) {
            FT_Done_Library(font->library);
            budget_detach(font->budget);
        } else if (font->library) FT_Done_FreeType(font->library);
        xl_ft_svg_hooks_destroy(font->svg_hooks);
    }
    free(font);
}

/* Keep the stream record and both callback owners alive across lazy reads,
 * including any work FreeType does while finalizing the face. */
struct FontReader {
    FT_StreamRec stream;
    Font *library;
    xl_ft_attachment_read read;
    xl_ft_attachment_close close;
    void *reader, *closer;
    xl_ft_reader_owner read_owner, close_owner;
    FT_Error error;
    FT_Bool started, closed;
};

FT_Bool xl_ft_reader_busy(void *handle)
{
    Font *font = handle;
    if (!font) return 0;
    return (font->library_owner ? font->library_owner : font)->in_reader;
}

static FT_ULong read_source(FT_Stream stream, FT_ULong offset, FT_Byte *data, FT_ULong count)
{
    FontReader *source = stream->descriptor.pointer;
    if (source->closed || source->error || source->library->in_reader ||
        offset > stream->size || (count && !data)) return count ? 0 : 1;
    FT_ULong left = stream->size - offset;
    xl_ft_attachment_request request = {.destination = data, .offset = offset, .count = count,
                                        .available = count < left ? count : left};
    source->library->in_reader = 1;
    source->error = source->read(&request, source->reader);
    source->library->in_reader = 0;
    if (source->error) return count ? 0 : 1;
    return request.written;
}

static void close_source(FT_Stream stream)
{
    FontReader *source = stream->descriptor.pointer;
    if (source->closed) return;
    source->closed = 1;
    source->library->in_reader = 1;
    source->close(source->closer);
    source->library->in_reader = 0;
}

static void release_reader(FontReader *source)
{
    close_source(&source->stream);
    source->close_owner.Drop(source->closer);
    source->read_owner.Drop(source->reader);
    free(source);
}

API void xl_ft_close(void *handle)
{
    Font *font = handle;
    if (!font) return;
    if (font->face) FT_Done_Face(font->face);
    if (font->incremental) {
        release_incremental(font->incremental);
        font->incremental = NULL;
    }
    if (font->reader) {
        release_reader(font->reader);
        font->reader = NULL;
    }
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

FT_Error xl_ft_new_library_owner(void **owner, FT_Library *library)
{
    *owner = NULL;
    *library = NULL;
    Font *font = make_font();
    FT_Error status = xl_ft_error(font);
    if (status) {
        xl_ft_close(font);
        return status;
    }
    *library = font->library;
    *owner = font;
    return FT_Err_Ok;
}

FT_Error xl_ft_share_library_owner(void *owner, FT_Library *library)
{
    Font *font = owner;
    *library = NULL;
    if (!font || !font->library) return FT_Err_Invalid_Library_Handle;
    if (xl_ft_svg_owner_busy(owner)) return FT_Err_Invalid_Argument;
    if (font->references == SIZE_MAX) return FT_Err_Out_Of_Memory;
    ++font->references;
    *library = font->library;
    return FT_Err_Ok;
}

API FT_Error xl_ft_library_new(void **out)
{
    FT_Library library;
    return xl_ft_new_library_owner(out, &library);
}

API FT_Error xl_ft_library_budget(XlFtBudget *budget, void **out)
{
    typedef struct { Font font; BudgetUse use; } BudgetFont;
    *out = NULL;
    BudgetFont *owner = calloc(1, sizeof(*owner));
    if (!owner) return FT_Err_Out_Of_Memory;
    FT_Error error = budget_attach(&owner->use, budget, &owner->font.library);
    if (error) {
        free(owner);
        return error;
    }
    owner->font.references = 1;
    owner->font.budget = &owner->use;
    *out = &owner->font;
    return FT_Err_Ok;
}

API FT_Library xl_ft_library_native(void *owner)
{
    return owner ? ((Font *)owner)->library : NULL;
}

SvgHooks **xl_ft_svg_hooks_storage(void *owner)
{
    Font *font = owner;
    if (!font) return NULL;
    if (font->library_owner) font = font->library_owner;
    return &font->svg_hooks;
}

API FT_Bool xl_ft_svg_glyph_busy(void *handle)
{
    const GlyphImage *image = handle;
    return image && xl_ft_svg_owner_busy(image->font);
}

API FT_Error xl_ft_svg_load_char(void *handle, FT_ULong code, FT_Int32 flags)
{
    Font *font = handle;
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(font, &frame);
    if (status) return status;
    return xl_ft_svg_leave(&frame, FT_Load_Char(font->face, code, flags));
}

API FT_Error xl_ft_svg_load_glyph(void *handle, FT_UInt index, FT_Int32 flags)
{
    Font *font = handle;
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(font, &frame);
    if (status) return status;
    return xl_ft_svg_leave(&frame, FT_Load_Glyph(font->face, index, flags));
}

API FT_Error xl_ft_svg_render_slot(void *handle, FT_UInt mode)
{
    Font *font = handle;
    if (mode >= FT_RENDER_MODE_MAX) return FT_Err_Invalid_Argument;
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(font, &frame);
    if (status) return status;
    return xl_ft_svg_leave(&frame, FT_Render_Glyph(font->face->glyph, (FT_Render_Mode)mode));
}

static FT_Error new_library_face(void *owner, Font **out)
{
    *out = NULL;
    FT_Library library;
    FT_Error status = xl_ft_share_library_owner(owner, &library);
    if (status) return status;
    Font *font = calloc(1, sizeof(*font));
    if (!font) {
        release_font(owner);
        return FT_Err_Out_Of_Memory;
    }
    font->library = library;
    font->library_owner = owner;
    font->references = 1;
    *out = font;
    return FT_Err_Ok;
}

API FT_Error xl_ft_incremental_new(void *library, int metrics, xl_ft_incremental_callback callback,
    void *user, const xl_ft_reader_owner *owner, void **out)
{
    if (!out) return FT_Err_Invalid_Argument;
    *out = NULL;
    if (!callback || !user || !owner || !owner->Hold || !owner->Drop)
        return FT_Err_Invalid_Argument;
    Font *font;
    FT_Error status = new_library_face(library, &font);
    if (status) return status;
    IncrementalSource *source = calloc(1, sizeof(*source));
    if (!source || !owner->Hold(user)) {
        free(source);
        xl_ft_close(font);
        return FT_Err_Out_Of_Memory;
    }
    source->callback = callback;
    source->user = user;
    source->owner = *owner;
    source->library = library;
    source->funcs.get_glyph_data = incremental_get;
    source->funcs.free_glyph_data = incremental_free;
    if (metrics) source->funcs.get_glyph_metrics = incremental_metrics;
    source->interface_record.funcs = &source->funcs;
    source->interface_record.object = (FT_Incremental)source;
    font->incremental = source;
    *out = font;
    return FT_Err_Ok;
}

static int incremental_start(Font *font, FT_Long index, FT_UInt options)
{
    if (!font || !font->incremental || font->incremental->started || index < 0 ||
        (options & ~OPEN_OPTIONS) || xl_ft_svg_owner_busy(font)) return 0;
    font->incremental->started = 1;
    return 1;
}

API FT_Error xl_ft_incremental_path(void *handle, const char *path, FT_Long index, FT_UInt options)
{
    if (!path || !*path || !incremental_start(handle, index, options)) return FT_Err_Invalid_Argument;
    return open_font_path(handle, path, index, options);
}

API FT_Error xl_ft_incremental_memory(void *handle, const uint8_t *data, size_t size,
                                      FT_Long index, FT_UInt options)
{
    if (!data || !size || size > LONG_MAX || !incremental_start(handle, index, options))
        return FT_Err_Invalid_Argument;
    return open_font_memory(handle, data, size, index, options);
}

/* Create the handle before starting the first callback. The xlang owner
 * can now close it even if an exception is delivered on return from open. */
API FT_Error xl_ft_reader_new(void *library, FT_ULong size,
    xl_ft_attachment_read read, void *reader, const xl_ft_reader_owner *read_owner,
    xl_ft_attachment_close close, void *closer, const xl_ft_reader_owner *close_owner, void **out)
{
    *out = NULL;
    if (!size || !read || !reader || !read_owner || !read_owner->Hold || !read_owner->Drop ||
        !close || !closer || !close_owner || !close_owner->Hold || !close_owner->Drop)
        return FT_Err_Invalid_Argument;

    Font *font;
    FT_Error status = new_library_face(library, &font);
    if (status) return status;
    FontReader *source = calloc(1, sizeof(*source));
    if (!source || !read_owner->Hold(reader)) {
        free(source);
        xl_ft_close(font);
        return FT_Err_Out_Of_Memory;
    }
    if (!close_owner->Hold(closer)) {
        read_owner->Drop(reader);
        free(source);
        xl_ft_close(font);
        return FT_Err_Out_Of_Memory;
    }
    source->library = library;
    source->read = read;
    source->close = close;
    source->reader = reader;
    source->closer = closer;
    source->read_owner = *read_owner;
    source->close_owner = *close_owner;
    source->stream = (FT_StreamRec){.size = size, .descriptor.pointer = source,
                                    .read = read_source, .close = close_source};
    font->reader = source;
    *out = font;
    return FT_Err_Ok;
}

API FT_Error xl_ft_reader_open(void *handle, FT_Long index)
{
    return xl_ft_reader_open_options(handle, index, 0);
}

API FT_Error xl_ft_reader_open_options(void *handle, FT_Long index, FT_UInt options)
{
    Font *font = handle;
    if (!font || !font->reader || font->reader->started || index < 0 ||
        (options & ~OPEN_OPTIONS) ||
        xl_ft_svg_owner_busy(font)) return FT_Err_Invalid_Argument;
    FontReader *source = font->reader;
    source->started = 1;
    FT_Open_Args args = {.flags = FT_OPEN_STREAM, .stream = &source->stream};
    FT_Error status = open_face_args(font, args, index, options);
    return source->error ? source->error : status;
}

API FT_Error xl_ft_reader_error(void *handle)
{
    Font *font = handle;
    return font && font->reader ? font->reader->error : FT_Err_Ok;
}

API FT_Error xl_ft_library_open(void *owner, const char *path, FT_Long index, void **out)
{
    return xl_ft_library_open_options(owner, path, index, 0, out);
}

API FT_Error xl_ft_library_open_options(void *owner, const char *path, FT_Long index, FT_UInt options, void **out)
{
    *out = NULL;
    Font *font;
    FT_Error status = new_library_face(owner, &font);
    if (!status) status = open_font_path(font, path, index, options);
    if (status) xl_ft_close(font);
    else *out = font;
    return status;
}

API FT_Error xl_ft_library_open_memory(void *owner, const uint8_t *data, size_t size, FT_Long index, void **out)
{
    return xl_ft_library_open_memory_options(owner, data, size, index, 0, out);
}

API FT_Error xl_ft_library_open_memory_options(void *owner, const uint8_t *data, size_t size, FT_Long index, FT_UInt options, void **out)
{
    *out = NULL;
    Font *font;
    FT_Error status = new_library_face(owner, &font);
    if (!status) status = open_font_memory(font, data, size, index, options);
    if (status) xl_ft_close(font);
    else *out = font;
    return status;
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
API const FT_Size_Metrics *xl_ft_size_metrics(FT_Face face)
{
    return face && face->size ? &face->size->metrics : NULL;
}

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
    FT_Error status = face && !face->size && mode != FT_KERNING_UNSCALED
        ? FT_Err_Invalid_Size_Handle : FT_Get_Kerning(face, left, right, mode, &distance);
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
    int status = font->library_owner || font->svg_hooks
        ? xl_ft_svg_load_char(font, value, FT_LOAD_RENDER)
        : FT_Load_Char(font->face, value, FT_LOAD_RENDER);
    if (status) return status;
    const FT_Bitmap *bitmap = &font->face->glyph->bitmap;
    if (bitmap->width && bitmap->rows &&
        bitmap->pixel_mode != FT_PIXEL_MODE_GRAY && bitmap->pixel_mode != FT_PIXEL_MODE_MONO) {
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
    if (bitmap_size(bitmap, &pitch, &length) || !length || !bitmap->width) return NULL;
    int mono = bitmap->pixel_mode == FT_PIXEL_MODE_MONO;
    size_t row_bytes = mono ? (bitmap->width - 1) / 8 + 1 : bitmap->width;
    if (pitch < row_bytes || bitmap->rows > SIZE_MAX / bitmap->width) return NULL;
    unsigned char *pixels = malloc((size_t)bitmap->width * bitmap->rows);
    if (!pixels) return NULL;
    for (unsigned int row = 0; row < bitmap->rows; ++row) {
        size_t from = bitmap->pitch < 0 ? bitmap->rows - 1 - row : row;
        const unsigned char *source = bitmap->buffer + from * pitch;
        unsigned char *target = pixels + (size_t)row * bitmap->width;
        if (mono) {
            /* FreeType packs the leftmost monochrome pixel into the high bit. */
            for (unsigned int x = 0; x < bitmap->width; ++x)
                target[x] = (source[x / 8] & (0x80u >> (x % 8))) ? 255 : 0;
        } else {
            memcpy(target, source, bitmap->width);
        }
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

FT_Error xl_ft_copy_library_glyph(void *owner, FT_Glyph glyph, void **output)
{
    *output = NULL;
    GlyphImage *image = reserve_glyph(owner);
    if (!image) return FT_Err_Out_Of_Memory;
    return publish_glyph(image, FT_Glyph_Copy(glyph, &image->glyph), output);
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

static FT_Error render_glyph(Font *font, FT_Glyph *glyph, FT_UInt mode, FT_Pos x, FT_Pos y)
{
    if (mode >= FT_RENDER_MODE_MAX || x == LONG_MIN || y == LONG_MIN) return FT_Err_Invalid_Argument;
    FT_Vector origin = { x, y };
    if ((*glyph)->format != FT_GLYPH_FORMAT_SVG)
        return FT_Glyph_To_Bitmap(glyph, (FT_Render_Mode)mode, x || y ? &origin : NULL, 0);
    SvgFrame frame;
    FT_Error status = xl_ft_svg_enter(font, &frame);
    if (status) return status;
    FT_Glyph original = *glyph;
    status = FT_Glyph_To_Bitmap(glyph, (FT_Render_Mode)mode, x || y ? &origin : NULL, 0);
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    /* FreeType 2.14 copies the dummy slot bitmap into its result and
       leaves the original allocation behind. 2.15 transfers it. */
    if (frame.detached_bitmap.buffer) {
        const FT_BitmapGlyph bitmap = *glyph != original && (*glyph)->format == FT_GLYPH_FORMAT_BITMAP
            ? (FT_BitmapGlyph)*glyph : NULL;
        if (!bitmap || bitmap->bitmap.buffer != frame.detached_bitmap.buffer)
            FT_Bitmap_Done(font->library, &frame.detached_bitmap);
    }
#endif
    status = xl_ft_svg_leave(&frame, status);
    if (status && original != *glyph) {
        FT_Done_Glyph(*glyph);
        *glyph = original;
    }
    return status;
}

API FT_Error xl_ft_glyph_convert(void *handle, FT_UInt mode, FT_Pos x, FT_Pos y)
{
    GlyphImage *image = handle;
    FT_Glyph old = image->glyph;
    FT_Error status = render_glyph(image->font, &image->glyph, mode, x, y);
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
    FT_Error status = render_glyph(image->font, &image->glyph, mode, x, y);
    if (!status && image->glyph == source->glyph) status = FT_Glyph_Copy(source->glyph, &image->glyph);
    return publish_glyph(image, status, output);
}

API FT_Error xl_ft_stroker_new(void *handle, void **output)
{
    *output = NULL;
    Font *font = handle ? handle : make_font();
    if (!font) return FT_Err_Out_Of_Memory;
    FT_Error status = font->error;
    Stroker *stroker = NULL;
    if (!status) {
        if (font->references < SIZE_MAX) stroker = calloc(1, sizeof(*stroker));
        status = stroker ? FT_Stroker_New(font->library, &stroker->native) : FT_Err_Out_Of_Memory;
    }
    if (status) {
        free(stroker);
        if (!handle) release_font(font);
        return status;
    }
    if (handle) ++font->references;
    stroker->font = font;
    *output = stroker;
    return FT_Err_Ok;
}

API void xl_ft_stroker_done(void *handle)
{
    Stroker *stroker = handle;
    if (!stroker) return;
    FT_Stroker_Done(stroker->native);
    release_font(stroker->font);
    free(stroker);
}

API FT_Error xl_ft_stroker_set(void *handle, FT_Fixed radius, FT_UInt cap, FT_UInt join, FT_Fixed limit)
{
    Stroker *stroker = handle;
    if (cap > FT_STROKER_LINECAP_SQUARE || join > FT_STROKER_LINEJOIN_MITER_FIXED)
        return FT_Err_Invalid_Argument;
    FT_Stroker_Set(stroker->native, radius, (FT_Stroker_LineCap)cap, (FT_Stroker_LineJoin)join, limit);
    stroker->path = PATH_READY;
    return FT_Err_Ok;
}

API void xl_ft_stroker_rewind(void *handle)
{
    Stroker *stroker = handle;
    FT_Stroker_Rewind(stroker->native);
    stroker->path = PATH_READY;
}

static FT_Error stroke_path_status(Stroker *stroker, FT_Error status, StrokerState on_success)
{
    stroker->path = status ? PATH_FAILED : on_success;
    return status;
}

API FT_Error xl_ft_stroker_parse(void *handle, FT_Outline *outline, FT_Bool open)
{
    Stroker *stroker = handle;
    if (!outline) return FT_Err_Invalid_Outline;
    return stroke_path_status(stroker, FT_Stroker_ParseOutline(stroker->native, outline, open), PATH_READY);
}

API FT_Error xl_ft_stroker_begin(void *handle, const FT_Vector *to, FT_Bool open)
{
    Stroker *stroker = handle;
    if (stroker->path != PATH_READY) return FT_Err_Invalid_Argument;
    FT_Vector position = *to;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    stroker->end = position;
    stroker->has_segment = 0;
#endif
    return stroke_path_status(stroker, FT_Stroker_BeginSubPath(stroker->native, &position, open), PATH_OPEN);
}

API FT_Error xl_ft_stroker_end(void *handle)
{
    Stroker *stroker = handle;
    if (stroker->path != PATH_OPEN) return FT_Err_Invalid_Argument;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    /* Older FreeType requires callers to skip EndSubPath for an empty path. */
    if (!stroker->has_segment) return stroke_path_status(stroker, FT_Err_Ok, PATH_READY);
#endif
    return stroke_path_status(stroker, FT_Stroker_EndSubPath(stroker->native), PATH_READY);
}

#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
static int adjacent(FT_Pos a, FT_Pos b)
{
    return a == b || (a < b ? a + 1 == b : b + 1 == a);
}

/* Match the old stroker's FT_IS_SMALL checks on successive curve points. */
static int coincident(FT_Vector a, FT_Vector b)
{
    return adjacent(a.x, b.x) && adjacent(a.y, b.y);
}
#endif

API FT_Error xl_ft_stroker_line(void *handle, const FT_Vector *to)
{
    Stroker *stroker = handle;
    if (stroker->path != PATH_OPEN) return FT_Err_Invalid_Argument;
    FT_Vector position = *to;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    stroker->has_segment |= position.x != stroker->end.x || position.y != stroker->end.y;
    stroker->end = position;
#endif
    return stroke_path_status(stroker, FT_Stroker_LineTo(stroker->native, &position), PATH_OPEN);
}

API FT_Error xl_ft_stroker_conic(void *handle, const FT_Vector *control, const FT_Vector *to)
{
    Stroker *stroker = handle;
    if (stroker->path != PATH_OPEN) return FT_Err_Invalid_Argument;
    FT_Vector via = *control, position = *to;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    stroker->has_segment |= !coincident(stroker->end, via) || !coincident(via, position);
    stroker->end = position;
#endif
    return stroke_path_status(stroker, FT_Stroker_ConicTo(stroker->native, &via, &position), PATH_OPEN);
}

API FT_Error xl_ft_stroker_cubic(void *handle, const FT_Vector *first, const FT_Vector *second, const FT_Vector *to)
{
    Stroker *stroker = handle;
    if (stroker->path != PATH_OPEN) return FT_Err_Invalid_Argument;
    FT_Vector via1 = *first, via2 = *second, position = *to;
#if FREETYPE_MAJOR == 2 && FREETYPE_MINOR < 15
    stroker->has_segment |= !coincident(stroker->end, via1) || !coincident(via1, via2) || !coincident(via2, position);
    stroker->end = position;
#endif
    return stroke_path_status(stroker, FT_Stroker_CubicTo(stroker->native, &via1, &via2, &position), PATH_OPEN);
}

API FT_Error xl_ft_stroker_counts(void *handle, FT_UInt *points, FT_UInt *contours)
{
    Stroker *stroker = handle;
    *points = *contours = 0;
    if (stroker->path != PATH_READY) return FT_Err_Invalid_Argument;
    return FT_Stroker_GetCounts(stroker->native, points, contours);
}

API FT_Error xl_ft_stroker_border_counts(void *handle, FT_UInt border, FT_UInt *points, FT_UInt *contours)
{
    Stroker *stroker = handle;
    *points = *contours = 0;
    if (stroker->path != PATH_READY || border > FT_STROKER_BORDER_RIGHT) return FT_Err_Invalid_Argument;
    return FT_Stroker_GetBorderCounts(stroker->native, (FT_StrokerBorder)border, points, contours);
}

static FT_Error copy_outline_with_capacity(FT_Library library, const FT_Outline *source, FT_UInt points,
                                           FT_UInt contours, FT_Outline *target)
{
    if (points > FT_OUTLINE_POINTS_MAX - (FT_UInt)source->n_points ||
        contours > FT_OUTLINE_CONTOURS_MAX - (FT_UInt)source->n_contours) return FT_Err_Array_Too_Large;
    FT_Error status = FT_Outline_New(library, points + source->n_points,
                                     (FT_Int)(contours + source->n_contours), target);
    if (status) return status;
    target->n_points = source->n_points;
    target->n_contours = source->n_contours;
    return FT_Outline_Copy(source, target);
}

typedef struct {
    GlyphImage *fresh;
    FT_Outline *outline;
    FT_Library library;
    FT_Outline replacement;
} StrokeExport;

static FT_Error prepare_stroke_export(Stroker *stroker, GlyphImage *image, FT_UInt points, FT_UInt contours,
                                      StrokeExport *target)
{
    if (!image) {
        image = reserve_glyph(stroker->font);
        if (!image) return FT_Err_Out_Of_Memory;
        target->fresh = image;
        FT_Error status = FT_New_Glyph(stroker->font->library, FT_GLYPH_FORMAT_OUTLINE, &image->glyph);
        if (status) return status;
    }
    target->outline = xl_ft_outline(image->glyph);
    if (!target->outline) return FT_Err_Invalid_Glyph_Format;
    target->library = image->glyph->library;
    if (points == 0) return FT_Err_Ok;
    return copy_outline_with_capacity(target->library, target->outline, points, contours, &target->replacement);
}

static FT_Error finish_stroke_export(StrokeExport *target, FT_Error status, void **created)
{
    if (target->replacement.flags & FT_OUTLINE_OWNER) {
        if (status) {
            FT_Outline_Done(target->library, &target->replacement);
        } else {
            FT_Outline_Done(target->library, target->outline);
            *target->outline = target->replacement;
        }
    }
    if (!target->fresh) return status;
    if (status) FT_Done_Glyph(target->fresh->glyph);
    return publish_glyph(target->fresh, status, created);
}

API FT_Error xl_ft_stroker_export(void *handle, void *destination, void **created)
{
    Stroker *stroker = handle;
    if (created) *created = NULL;
    if (!destination && !created) return FT_Err_Invalid_Argument;
    FT_UInt points, contours;
    FT_Error status = xl_ft_stroker_counts(stroker, &points, &contours);
    if (status) return status;
    StrokeExport target = {0};
    status = prepare_stroke_export(stroker, destination, points, contours, &target);
    if (!status && points) FT_Stroker_Export(stroker->native, &target.replacement);
    return finish_stroke_export(&target, status, created);
}

API FT_Error xl_ft_stroker_export_border(void *handle, FT_UInt border, void *destination, void **created)
{
    Stroker *stroker = handle;
    if (created) *created = NULL;
    if (!destination && !created) return FT_Err_Invalid_Argument;
    FT_UInt points, contours;
    FT_Error status = xl_ft_stroker_border_counts(stroker, border, &points, &contours);
    if (status) return status;
    StrokeExport target = {0};
    status = prepare_stroke_export(stroker, destination, points, contours, &target);
    if (!status && points) FT_Stroker_ExportBorder(stroker->native, (FT_StrokerBorder)border, &target.replacement);
    return finish_stroke_export(&target, status, created);
}

API FT_Error xl_ft_stroke_copy(void *handle, void *stroke, void **output)
{
    GlyphImage *source = handle;
    Stroker *stroker = stroke;
    *output = NULL;
    if (!xl_ft_outline(source->glyph)) return FT_Err_Invalid_Argument;
    GlyphImage *image = reserve_glyph(source->font);
    if (!image) return FT_Err_Out_Of_Memory;
    image->glyph = source->glyph;
    FT_Error status = FT_Glyph_Stroke(&image->glyph, stroker->native, 0);
    return publish_glyph(image, stroke_path_status(stroker, status, PATH_READY), output);
}

API FT_Error xl_ft_stroke_border_copy(void *handle, void *stroke, FT_Bool inside, void **output)
{
    GlyphImage *source = handle;
    Stroker *stroker = stroke;
    *output = NULL;
    if (!xl_ft_outline(source->glyph)) return FT_Err_Invalid_Argument;
    GlyphImage *image = reserve_glyph(source->font);
    if (!image) return FT_Err_Out_Of_Memory;
    image->glyph = source->glyph;
    FT_Error status = FT_Glyph_StrokeBorder(&image->glyph, stroker->native, inside, 0);
    return publish_glyph(image, stroke_path_status(stroker, status, PATH_READY), output);
}

API FT_Error xl_ft_stroke_replace(void *handle, void *stroke)
{
    GlyphImage *source = handle;
    Stroker *stroker = stroke;
    if (!xl_ft_outline(source->glyph)) return FT_Err_Invalid_Argument;
    FT_Error status = FT_Glyph_Stroke(&source->glyph, stroker->native, 1);
    return stroke_path_status(stroker, status, PATH_READY);
}

API FT_Error xl_ft_stroke_border_replace(void *handle, void *stroke, FT_Bool inside)
{
    GlyphImage *source = handle;
    Stroker *stroker = stroke;
    if (!xl_ft_outline(source->glyph)) return FT_Err_Invalid_Argument;
    FT_Error status = FT_Glyph_StrokeBorder(&source->glyph, stroker->native, inside, 1);
    return stroke_path_status(stroker, status, PATH_READY);
}

API FT_Error xl_ft_bitmap_create(void *owner, const FT_Bitmap *source, void **output)
{
    *output = NULL;
    Font *font = owner ? owner : make_font();
    if (!font) return FT_Err_Out_Of_Memory;
    xl_ft_bitmap *image = NULL;
    FT_Error status = font->error;
    if (!status && font->references != SIZE_MAX) image = calloc(1, sizeof(*image));
    if (!status && !image) status = FT_Err_Out_Of_Memory;
    if (!status) {
        image->font = font;
        image->library = font->library;
        FT_Bitmap_Init(&image->bitmap);
        if (source) status = xl_ft_copy_bitmap_source(font->library, source, &image->bitmap);
    }
    if (status) {
        if (image) FT_Bitmap_Done(font->library, &image->bitmap);
        free(image);
        if (!owner) release_font(font);
        return status;
    }
    if (owner) ++font->references;
    *output = image;
    return FT_Err_Ok;
}

API FT_Error xl_ft_bitmap_destroy(void *handle)
{
    xl_ft_bitmap *image = handle;
    if (!image) return FT_Err_Ok;
    FT_Error status = FT_Bitmap_Done(image->library, &image->bitmap);
    release_font(image->font);
    free(image);
    return status;
}

API void *xl_ft_glyph_library_owner(void *image) { return ((GlyphImage *)image)->font; }

API const FT_Bitmap *xl_ft_owned_bitmap(void *handle) { return &((const xl_ft_bitmap *)handle)->bitmap; }

API FT_Error xl_ft_get_mm_var(void *handle, void **output)
{
    Font *font = handle;
    *output = NULL;
    if (font->references == SIZE_MAX) return FT_Err_Out_Of_Memory;
    FT_MM_Var *variation = NULL;
    FT_Error status = FT_Get_MM_Var(font->face, &variation);
    if (!status) {
        ++font->references;
        *output = variation;
    }
    return status;
}

API FT_Error xl_ft_done_mm_var(void *handle, void *variation)
{
    if (!variation) return FT_Err_Ok;
    Font *font = handle;
    FT_Error status = FT_Done_MM_Var(font->library, variation);
    release_font(font);
    return status;
}
