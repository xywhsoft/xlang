#include "../include/freetype_attachment_abi.h"
#include FT_MODULE_H

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(FT_Err_Invalid_Stream_Operation == 85, "stream callback failure status");

typedef struct {
    const FT_Byte *data;
    size_t size;
    unsigned reads, closes;
    FT_Error fail;
} Reader;

static FT_Error read_metrics(xl_ft_attachment_request *request, void *opaque)
{
    Reader *reader = opaque;
    ++reader->reads;
    if (reader->fail) return reader->fail;
    size_t offset = xl_ft_attachment_offset(request);
    size_t count = xl_ft_attachment_count(request);
    assert(offset <= reader->size && xl_ft_attachment_written(request) == 0);
    if (count > reader->size - offset) count = reader->size - offset;
    assert(xl_ft_attachment_write(request, reader->data, reader->size, reader->size, 1) ==
           FT_Err_Invalid_Argument);
    assert(xl_ft_attachment_write(request, reader->data, reader->size, offset, count / 2) == 0);
    assert(xl_ft_attachment_written(request) == count / 2);
    assert(xl_ft_attachment_write(request, reader->data, reader->size,
                                  offset + count / 2, count - count / 2) == 0);
    assert(xl_ft_attachment_written(request) == count);
    return FT_Err_Ok;
}

static FT_Error read_short(xl_ft_attachment_request *request, void *opaque)
{
    Reader *reader = opaque;
    ++reader->reads;
    assert(xl_ft_attachment_written(request) == 0);
    return FT_Err_Ok;
}

static void close_metrics(void *opaque)
{
    Reader *reader = opaque;
    ++reader->closes;
}

static void check_kerning(FT_Face face)
{
    FT_UInt glyph = FT_Get_Char_Index(face, 65);
    FT_Vector pair = {0};
    FT_Fixed first = 0, last = 0, tight = 0, loose = 0;
    assert(glyph && FT_Get_Kerning(face, glyph, glyph, FT_KERNING_UNSCALED, &pair) == 0);
    assert(FT_Get_Track_Kerning(face, 16L << 16, 0, &tight) == 0);
    assert(FT_Get_Track_Kerning(face, 16L << 16, 1, &loose) == 0);
    assert(FT_Get_Track_Kerning(face, 6L << 16, 0, &first) == 0);
    assert(FT_Get_Track_Kerning(face, 30L << 16, 0, &last) == 0);
    assert(pair.x == -35 && !pair.y && tight == -131072 && loose == 131072);
    assert(first == -65536 && last == -196608);
}

static FT_Byte *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0 && fseek(file, 0, SEEK_SET) == 0);
    *size = (size_t)length;
    FT_Byte *data = malloc(*size);
    assert(data && fread(data, 1, *size, file) == *size);
    assert(fclose(file) == 0);
    return data;
}

static void check_stream(FT_Face face, Reader initial)
{
    Reader reader = initial;
    assert(xl_ft_attach_stream(face, (FT_ULong)reader.size, read_metrics, &reader, close_metrics, &reader) == 0);
    assert(reader.reads && reader.closes == 1);
    check_kerning(face);
    reader = initial;
    reader.fail = FT_Err_Invalid_Stream_Operation;
    assert(xl_ft_attach_stream(face, (FT_ULong)reader.size, read_metrics, &reader, close_metrics, &reader) ==
           FT_Err_Invalid_Stream_Operation);
    assert(reader.reads == 1 && reader.closes == 1);
    FT_Fixed missing = 0;
    assert(FT_Get_Track_Kerning(face, 16L << 16, 0, &missing) != 0);
    reader = initial;
    assert(xl_ft_attach_stream(face, (FT_ULong)reader.size, read_short, &reader, close_metrics, &reader));
    assert(reader.reads && reader.closes == 1);
    assert(xl_ft_attach_stream(face, (FT_ULong)reader.size, NULL, NULL, close_metrics, &reader) ==
           FT_Err_Invalid_Argument);
    assert(reader.closes == 1);
}

typedef struct {
    size_t live;
    int fail_next;
} Allocator;

static void *test_alloc(FT_Memory memory, long size)
{
    Allocator *state = memory->user;
    if (state->fail_next) {
        state->fail_next = 0;
        return NULL;
    }
    void *block = malloc((size_t)size);
    if (block) ++state->live;
    return block;
}

static void test_free(FT_Memory memory, void *block)
{
    if (!block) return;
    Allocator *state = memory->user;
    assert(state->live);
    --state->live;
    free(block);
}

static void *test_realloc(FT_Memory memory, long old_size, long size, void *block)
{
    (void)old_size;
    if (!block) return test_alloc(memory, size);
    Allocator *state = memory->user;
    if (state->fail_next) {
        state->fail_next = 0;
        return NULL;
    }
    return realloc(block, (size_t)size);
}

static void check_allocator(const char *path, Reader input)
{
    Allocator state = {0};
    struct FT_MemoryRec_ memory = {.user = &state, .alloc = test_alloc,
                                    .free = test_free, .realloc = test_realloc};
    FT_Library library;
    FT_Face face;
    assert(FT_New_Library(&memory, &library) == 0);
    FT_Add_Default_Modules(library);
    assert(FT_New_Face(library, path, 0, &face) == 0);
    assert(xl_ft_attach_memory(face, input.data, input.size) == 0);
    check_kerning(face);
    size_t baseline = state.live;
    state.fail_next = 1;
    assert(xl_ft_attach_memory(face, input.data, input.size) == FT_Err_Out_Of_Memory);
    assert(!state.fail_next && state.live == baseline);
    check_kerning(face);
    state.fail_next = 1;
    Reader failure = input;
    assert(xl_ft_attach_stream(face, (FT_ULong)input.size, read_metrics, &failure, close_metrics, &failure) ==
           FT_Err_Out_Of_Memory);
    assert(failure.closes == 1 && !state.fail_next && state.live < baseline);
    FT_Fixed missing = 0;
    assert(FT_Get_Track_Kerning(face, 16L << 16, 0, &missing) != 0);
    assert(xl_ft_attach_memory(face, input.data, input.size) == 0);
    assert(state.live == baseline);
    check_kerning(face);
    assert(FT_Done_Face(face) == 0 && FT_Done_Library(library) == 0 && !state.live);
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FT_Library library;
    FT_Face from_file, from_memory, from_stream;
    assert(FT_Init_FreeType(&library) == 0);
    assert(FT_New_Face(library, argv[1], 0, &from_file) == 0);
    assert(xl_ft_attach_file(from_file, argv[2]) == 0);
    check_kerning(from_file);
    FT_Error missing_path = FT_Attach_File(from_file, "");
    assert(missing_path && xl_ft_attach_file(from_file, "") == missing_path);
    check_kerning(from_file);
    assert(FT_New_Face(library, argv[1], 0, &from_memory) == 0);
    assert(FT_New_Face(library, argv[1], 0, &from_stream) == 0);
    size_t size = 0;
    FT_Byte *data = read_file(argv[2], &size);
    FT_Byte *discard = read_file(argv[2], &size);
    assert(xl_ft_attach_memory(from_memory, discard, size) == 0);
    free(discard);
    check_kerning(from_memory);
    assert(xl_ft_attach_memory(from_memory, data, (size_t)LONG_MAX + 1u) == FT_Err_Invalid_Argument);
    check_kerning(from_memory);
    Reader reader = {.data = data, .size = size};
    check_stream(from_stream, reader);
    check_allocator(argv[1], reader);
    free(data);
    assert(FT_Done_Face(from_stream) == 0 && FT_Done_Face(from_memory) == 0 && FT_Done_Face(from_file) == 0);
    assert(FT_Done_FreeType(library) == 0);
    puts("FreeType native attachment ok");
}
