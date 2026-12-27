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

static FT_Error glyph_event(xl_ft_incremental_request *request, void *user)
{
    Source *src = user;
    assert(src->refs == 1 && xl_ft_svg_owner_busy(src->library));
    assert(xl_ft_incremental_index(request) != 0);
    switch (xl_ft_incremental_event(request)) {
    case 1:
        ++src->reads;
        assert(xl_ft_incremental_update(request, 0, 0, 0, 0) == FT_Err_Invalid_Argument);
        assert(xl_ft_incremental_supply(request, NULL, 1, 0, 1) == FT_Err_Invalid_Argument);
        assert(xl_ft_incremental_supply(request, src->data, src->length, SIZE_MAX, 1) == FT_Err_Invalid_Argument);
        assert(!xl_ft_incremental_supply(request, NULL, 0, 0, 0));
        assert(xl_ft_incremental_supply(request, NULL, 0, 0, 0) == FT_Err_Invalid_Argument);
        return src->error;
    case 2:
        assert(!xl_ft_incremental_length(request));
        assert(xl_ft_incremental_supply(request, NULL, 0, 0, 0) == FT_Err_Invalid_Argument);
        ++src->closes;
        return FT_Err_Ok;
    case 3:
        ++src->seeks;
        assert(!xl_ft_incremental_update(request, -3, 4, 721, 920));
        assert(xl_ft_incremental_metric(request, 0) == -3);
        assert(xl_ft_incremental_metric(request, 1) == 4);
        assert(xl_ft_incremental_metric(request, 2) == 721);
        assert(xl_ft_incremental_metric(request, 3) == 920);
        return FT_Err_Ok;
    default:
        return FT_Err_Invalid_Argument;
    }
}

static void incremental_ownership(Source src)
{
    const xl_ft_reader_owner owner = {.Hold = retain_source, .Drop = release_source};
    void *font = NULL;
    assert(xl_ft_incremental_new(src.library, 0, NULL, &src, &owner, &font) == FT_Err_Invalid_Argument);
    assert(!font && !src.holds && !src.refs);

    src.fail = 1;
    assert(xl_ft_incremental_new(src.library, 1, glyph_event, &src, &owner, &font) == FT_Err_Out_Of_Memory);
    assert(!font && src.holds == 1 && !src.refs);
    assert(!xl_ft_incremental_new(src.library, 1, glyph_event, &src, &owner, &font));
    assert(src.refs == 1 && src.holds == 2);
    assert(xl_ft_incremental_path(font, "", 0, 0) == FT_Err_Invalid_Argument);
    assert(xl_ft_incremental_memory(font, src.data, src.length, -1, 0) == FT_Err_Invalid_Argument);
    assert(xl_ft_incremental_memory(font, src.data, src.length, 0, 8) == FT_Err_Invalid_Argument);
    assert(!xl_ft_incremental_memory(font, src.data, src.length, 0, 0));
    assert(xl_ft_incremental_memory(font, src.data, src.length, 0, 0) == FT_Err_Invalid_Argument);
    FT_Face face = xl_ft_face(font);

    src.error = FT_Err_Invalid_Table;
    assert(FT_Load_Char(face, 65, FT_LOAD_NO_SCALE) != 0);
    assert(xl_ft_incremental_take_error(font) == src.error && !xl_ft_incremental_take_error(font));
    assert(src.reads == 1 && !src.closes);
    src.error = 0;
    assert(!FT_Load_Char(face, 65, FT_LOAD_NO_SCALE));
    assert(src.reads == 2 && src.closes == 1 && src.seeks);
    assert(face->glyph->metrics.horiAdvance == 721);
    xl_ft_close(font);
    assert(!src.refs && src.holds == 2 && src.closes == 1);

    assert(!xl_ft_incremental_new(src.library, 0, glyph_event, &src, &owner, &font));
    assert(xl_ft_incremental_memory(font, src.data, 1, 0, 0));
    assert(xl_ft_incremental_memory(font, src.data, src.length, 0, 0) == FT_Err_Invalid_Argument);
    xl_ft_close(font);
    assert(!src.refs && src.holds == 3);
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
    incremental_ownership(src);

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
