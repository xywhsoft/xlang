#include "freetype_library_abi.h"
#include "freetype_svg_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    void *library;
    FT_Byte *data;
    FT_ULong length;
    unsigned holds, refs, fail, reads, seeks, closes;
    FT_Error error;
} Source;

static bool retain_source(const void *handle)
{
    Source *src = (Source *)handle;
    if (++src->holds == src->fail) return false;
    ++src->refs;
    return true;
}

static bool release_source(const void *handle)
{
    Source *src = (Source *)handle;
    assert(src->refs);
    --src->refs;
    return true;
}

static FT_Error provide(xl_ft_attachment_request *request, void *user)
{
    Source *src = user;
    assert(src->refs == 2 && !src->closes && xl_ft_svg_owner_busy(src->library));
    if (src->error) return src->error;

    FT_ULong offset = xl_ft_attachment_offset(request);
    FT_ULong count = xl_ft_attachment_count(request);
    assert(offset <= src->length);
    if (!count) {
        ++src->seeks;
        return FT_Err_Ok;
    }
    ++src->reads;
    if (count > src->length - offset) count = src->length - offset;
    assert(xl_ft_attachment_write(request, src->data, src->length, offset, count + 1) == FT_Err_Invalid_Argument);
    assert(!xl_ft_attachment_written(request));
    return xl_ft_attachment_write(request, src->data, src->length, offset, count);
}

static void finish(void *user)
{
    Source *src = user;
    assert(src->refs == 2 && !src->closes && xl_ft_svg_owner_busy(src->library));
    ++src->closes;
}

static FT_Error prepare(Source *src, void **out)
{
    const xl_ft_reader_owner owner = {.Hold = retain_source, .Drop = release_source};
    return xl_ft_reader_new(src->library, src->length, provide, src, &owner, finish, src, &owner, out);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file && !fseek(file, 0, SEEK_END));
    long size = ftell(file);
    assert(size > 0 && !fseek(file, 0, SEEK_SET));
    Source src = {.length = (FT_ULong)size, .data = malloc((size_t)size)};
    assert(src.data && fread(src.data, 1, (size_t)size, file) == (size_t)size);
    fclose(file);
    assert(!xl_ft_library_new(&src.library));

    void *font = NULL;
    for (unsigned i = 1; i <= 2; ++i) {
        src.holds = 0;
        src.fail = i;
        assert(prepare(&src, &font) == FT_Err_Out_Of_Memory);
        assert(!src.refs && !src.closes && !font && src.holds == i);
    }
    src.fail = 0;
    assert(!prepare(&src, &font) && src.refs == 2);
    assert(xl_ft_reader_open_options(font, 0, 8) == FT_Err_Invalid_Argument);
    assert(!src.reads && !src.seeks && !src.closes);
    assert(xl_ft_reader_open(font, -1) == FT_Err_Invalid_Argument);
    xl_ft_close(font);
    assert(src.closes == 1 && !src.refs);

    src.closes = 0;
    src.error = FT_Err_Invalid_Stream_Operation;
    assert(!prepare(&src, &font));
    assert(xl_ft_reader_open(font, 0) == src.error && xl_ft_reader_error(font) == src.error);
    xl_ft_close(font);
    assert(src.closes == 1 && !src.refs);

    src.closes = src.error = 0;
    assert(!prepare(&src, &font) && !xl_ft_reader_open(font, 0));
    assert(xl_ft_reader_open(font, 0) == FT_Err_Invalid_Argument);
    assert(src.reads && src.seeks && !src.closes && !xl_ft_reader_error(font));
    unsigned before = src.reads;
    xl_ft_close(src.library);
    FT_Face face = xl_ft_face(font);
    assert(!FT_Set_Pixel_Sizes(face, 0, 18) && !FT_Load_Char(face, 65, FT_LOAD_RENDER));
    assert(src.reads > before && !src.closes);
    xl_ft_close(font);
    assert(src.closes == 1 && !src.refs);
    free(src.data);
    puts("FreeType stream ownership rollback and lazy reads ok");
    return 0;
}
