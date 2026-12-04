#include "freetype_outline_abi.h"
#include FT_MODULE_H

#include <assert.h>
#include <stdlib.h>

struct allocator {
    unsigned calls;
    unsigned fail;
    size_t live;
};

static void *allocate(FT_Memory memory, long size)
{
    struct allocator *state = memory->user;
    if (++state->calls == state->fail) return NULL;
    void *block = malloc((size_t)size);
    if (block) ++state->live;
    return block;
}

static void release(FT_Memory memory, void *block)
{
    struct allocator *state = memory->user;
    if (block) {
        assert(state->live > 0);
        --state->live;
        free(block);
    }
}

static void *resize(FT_Memory memory, long current, long size, void *block)
{
    (void)current;
    if (!block) return allocate(memory, size);
    if (!size) {
        release(memory, block);
        return NULL;
    }
    struct allocator *state = memory->user;
    if (++state->calls == state->fail) return NULL;
    return realloc(block, (size_t)size);
}

int main(void)
{
    struct allocator state = {0};
    struct FT_MemoryRec_ memory = {&state, allocate, release, resize};
    FT_Library library;
    assert(FT_New_Library(&memory, &library) == 0);
    FT_Glyph glyph;
    assert(FT_New_Glyph(library, FT_GLYPH_FORMAT_OUTLINE, &glyph) == 0);

    const FT_Vector original[] = {{0,0}, {64,64}, {128,0}};
    const FT_Vector replacement[] = {{20,0}, {64,64}, {128,0}, {64,-64}};
    const uint8_t tags[] = {FT_CURVE_TAG_ON, FT_CURVE_TAG_CONIC, FT_CURVE_TAG_ON, FT_CURVE_TAG_ON};
    const uint16_t old_end[] = {2};
    const uint16_t new_end[] = {3};
    assert(xl_ft_outline_replace(glyph, original, tags, 3, old_end, 1, 0) == 0);
    FT_Outline *outline = xl_ft_outline(glyph);
    assert(outline && outline->n_points == 3 && outline->points[0].x == 0);
    size_t before = state.live;
    FT_Vector *old_points = outline->points;

    // FT_Outline_New allocates the point, tag and contour arrays separately.
    for (unsigned failure = 1; failure <= 3; ++failure) {
        state.calls = 0;
        state.fail = failure;
        assert(xl_ft_outline_replace(glyph, replacement, tags, 4, new_end, 1, 0) == FT_Err_Out_Of_Memory);
        assert(outline->n_points == 3 && outline->points == old_points && state.live == before);
    }
    state.fail = 0;
    assert(xl_ft_outline_replace(glyph, replacement, tags, 4, old_end, 1, 0) == FT_Err_Invalid_Outline);
    assert(outline->n_points == 3 && outline->points == old_points && state.live == before);
    assert(xl_ft_outline_replace(glyph, replacement, tags, 4, new_end, 1, FT_OUTLINE_EVEN_ODD_FILL) == 0);
    assert(outline->n_points == 4 && outline->points[0].x == 20 && state.live == before);
    assert(outline->flags == (FT_OUTLINE_OWNER | FT_OUTLINE_EVEN_ODD_FILL));

    FT_Done_Glyph(glyph);
    assert(FT_Done_Library(library) == 0);
    assert(state.live == 0);
    return 0;
}
