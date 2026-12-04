#include "freetype_binding_abi.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned allocations;
static unsigned fail_at;
static unsigned live;

void *test_calloc(size_t count, size_t size)
{
    if (++allocations == fail_at) return NULL;
    void *data = calloc(count, size);
    if (data) ++live;
    return data;
}

void *test_malloc(size_t size)
{
    if (++allocations == fail_at) return NULL;
    void *data = malloc(size);
    if (data) ++live;
    return data;
}

void test_free(void *data)
{
    if (data) {
        assert(live > 0);
        --live;
    }
    free(data);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0 && fseek(file, 0, SEEK_SET) == 0);
    size_t size = (size_t)length;
    uint8_t *data = malloc(size);
    assert(data && fread(data, 1, size, file) == size);
    assert(fclose(file) == 0);

    for (unsigned failed_call = 1; failed_call <= 2; ++failed_call) {
        allocations = 0;
        fail_at = failed_call;
        void *font = xl_ft_open_memory(data, size, 0);
        assert(xl_ft_error(font) == FT_Err_Out_Of_Memory);
        xl_ft_close(font);
        assert(live == 0);
    }

    fail_at = 0;
    void *font = xl_ft_open_memory(data, size, 1);
    assert(xl_ft_error(font) != 0);
    xl_ft_close(font);
    assert(live == 0);

    font = xl_ft_open_memory(data, size, 0);
    assert(xl_ft_error(font) == 0 && live == 2);
    memset(data, 0, size);
    free(data);
    FT_Face face = xl_ft_face(font);
    assert(FT_Set_Pixel_Sizes(face, 0, 18) == 0);
    assert(FT_Get_Char_Index(face, 65) != 0);
    assert(FT_Load_Char(face, 65, FT_LOAD_DEFAULT) == 0);
    assert(xl_ft_glyph_metrics(face)->horiAdvance > 0);
    xl_ft_close(font);
    assert(live == 0);
    return 0;
}
