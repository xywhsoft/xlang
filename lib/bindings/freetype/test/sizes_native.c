#include "../include/freetype_sizes_abi.h"
#include FT_ADVANCES_H

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

_Static_assert(FT_TRUETYPE_ENGINE_TYPE_NONE == 0, "unsupported engine");
_Static_assert(FT_TRUETYPE_ENGINE_TYPE_UNPATENTED == 1, "legacy engine");
_Static_assert(FT_TRUETYPE_ENGINE_TYPE_PATENTED == 2, "full bytecode engine");

typedef struct {
    size_t live;
    unsigned until_failure;
} Allocator;

static int should_fail(Allocator *state)
{
    return state->until_failure && --state->until_failure == 0;
}

static void *allocate_block(FT_Memory memory, long bytes)
{
    Allocator *state = memory->user;
    if (should_fail(state)) return NULL;
    void *block = malloc((size_t)bytes);
    if (block) ++state->live;
    return block;
}

static void free_block(FT_Memory memory, void *block)
{
    if (!block) return;
    Allocator *state = memory->user;
    assert(state->live);
    --state->live;
    free(block);
}

static void *resize_block(FT_Memory memory, long current, long bytes, void *block)
{
    (void)current;
    if (!block) return allocate_block(memory, bytes);
    if (should_fail(memory->user)) return NULL;
    return realloc(block, (size_t)bytes);
}

static void provoke_allocation_failure(const char *path)
{
    Allocator state = {0};
    struct FT_MemoryRec_ memory = {.user = &state, .alloc = allocate_block,
                                    .free = free_block, .realloc = resize_block};
    FT_Library library;
    FT_Face face;
    assert(FT_New_Library(&memory, &library) == 0);
    FT_Add_Default_Modules(library);
    assert(FT_New_Face(library, path, 0, &face) == 0);
    assert(FT_Set_Pixel_Sizes(face, 13, 13) == 0);
    FT_Size original = face->size;
    size_t before = state.live;
    unsigned failed = 0;
    for (unsigned i = 1; i <= 8; ++i) {
        void *result = original;
        state.until_failure = i;
        FT_Error error = xl_ft_new_size(face, &result);
        state.until_failure = 0;
        assert(face->size == original && original->metrics.y_ppem == 13);
        if (!error) {
            assert(result && FT_Done_Size(xl_ft_size_handle(result)) == 0);
            assert(state.live == before);
            break;
        }
        assert(error == FT_Err_Out_Of_Memory && result == NULL && state.live == before);
        ++failed;
    }
    assert(failed >= 3 && failed < 8);
    assert(FT_Done_Face(face) == 0 && FT_Done_Library(library) == 0 && state.live == 0);
}

static void check_sizes(FT_Library library, const char *path)
{
    FT_Face face;
    assert(FT_New_Face(library, path, 0, &face) == 0);
    assert(FT_Set_Pixel_Sizes(face, 13, 13) == 0);
    assert(!FT_Face_CheckTrueTypePatents(face));
    assert(!FT_Face_SetUnpatentedHinting(face, 1) && !FT_Face_SetUnpatentedHinting(face, 0));
    assert(xl_ft_truetype_engine_type(library) == (FT_UInt)FT_Get_TrueType_Engine_Type(library));
    FT_Size original = xl_ft_size_handle(xl_ft_active_size(face));
    void *a = NULL, *b = NULL;
    assert(xl_ft_new_size(face, &a) == 0 && xl_ft_active_size(face) == original);
    assert(xl_ft_new_size(face, &b) == 0 && xl_ft_active_size(face) == original);
    FT_Size small = xl_ft_size_handle(a), large = xl_ft_size_handle(b);
    assert(small->face == face && large->face == face && !xl_ft_size_is_active(small));
    assert(!xl_ft_metrics_of_size(small)->y_ppem);
    assert(FT_Activate_Size(small) == 0 && FT_Set_Pixel_Sizes(face, 19, 19) == 0);
    assert(FT_Activate_Size(large) == 0 && FT_Set_Pixel_Sizes(face, 27, 27) == 0);
    assert(xl_ft_metrics_of_size(original)->y_ppem == 13);
    assert(xl_ft_metrics_of_size(small)->y_ppem == 19 && xl_ft_metrics_of_size(large)->y_ppem == 27);
    unsigned glyph = FT_Get_Char_Index(face, 65);
    FT_Fixed advance27 = 0, advance19 = 0;
    assert(glyph && FT_Get_Advance(face, glyph, FT_LOAD_NO_HINTING, &advance27) == 0);
    assert(FT_Activate_Size(small) == 0 && xl_ft_size_is_active(small));
    assert(FT_Get_Advance(face, glyph, FT_LOAD_NO_HINTING, &advance19) == 0);
    assert(advance27 == 1061681L && advance19 == 747113L);
    assert(FT_Done_Size(small) == 0 && xl_ft_active_size(face) == original);
    assert(FT_Done_Size(original) == 0 && xl_ft_size_is_active(large));
    assert(FT_Done_Size(large) == 0 && !xl_ft_active_size(face) && !xl_ft_size_metrics(face));
    assert(FT_Set_Pixel_Sizes(face, 20, 20) == FT_Err_Invalid_Size_Handle);
    FT_Pos x = 1, y = 1;
    assert(xl_ft_kerning(face, glyph, glyph, FT_KERNING_DEFAULT, &x, &y) == FT_Err_Invalid_Size_Handle);
    assert(!x && !y && xl_ft_kerning(face, glyph, glyph, FT_KERNING_UNSCALED, &x, &y) == 0);
    void *fresh = NULL;
    assert(xl_ft_new_size(face, &fresh) == 0 && !xl_ft_active_size(face));
    assert(FT_Activate_Size(xl_ft_size_handle(fresh)) == 0 && FT_Set_Pixel_Sizes(face, 21, 21) == 0);
    assert(xl_ft_metrics_of_size(xl_ft_size_handle(fresh))->y_ppem == 21);
    assert(FT_Done_Face(face) == 0);
}

static void check_bitmap(FT_Library library, const char *path)
{
    FT_Face face;
    assert(FT_New_Face(library, path, 0, &face) == 0);
    assert(FT_Done_Size(face->size) == 0);
    assert(xl_ft_select_size(face, 0) == FT_Err_Invalid_Size_Handle);
    assert(xl_ft_select_size(face, -1) == FT_Err_Invalid_Argument);
    FT_Size new_size;
    assert(FT_New_Size(face, &new_size) == 0 && FT_Activate_Size(new_size) == 0);
    assert(xl_ft_select_size(face, 0) == 0 && new_size->metrics.y_ppem == 8);
    assert(FT_Done_Face(face) == 0);
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    FT_Library library;
    assert(FT_Init_FreeType(&library) == 0);
    check_sizes(library, argv[1]);
    check_bitmap(library, argv[2]);
    assert(FT_Done_FreeType(library) == 0);
    provoke_allocation_failure(argv[1]);
    puts("FreeType native multiple sizes ok");
}
