#include "freetype_metadata_abi.h"

#include <assert.h>
#include <stdio.h>

static void expect_text(xstrview actual, const char *expected)
{
    if (!expected) {
        assert(!actual.Data && !actual.Size);
        return;
    }
    assert(actual.Data && actual.Size == strlen(expected));
    assert(!memcmp(actual.Data, expected, actual.Size));
}

int main(void)
{
    const char *names[256] = {0};
    const char *messages[256] = {0};
    int count = 0;
#define FT_ERRORDEF_(label, value, text)                         \
    assert(FT_Err_ ## label == value && !names[value]);          \
    names[value] = "FT_Err_" #label;                             \
    messages[value] = text;                                     \
    count++;
#define FT_NOERRORDEF_ FT_ERRORDEF_
#include <freetype/fterrdef.h>
#undef FT_NOERRORDEF_
#undef FT_ERRORDEF_
    assert(count == 95);
#define FT_ERR_PREFIX FT_Err_
    for (int status = 0; status <= 0xFFFF; status++) {
        int base = status % 256;
        assert(xl_ft_error_base(status) == base);
        assert(xl_ft_error_module(status) == (unsigned)(status - base));
        assert(FT_ERR_EQ(status, Invalid_Argument) == (base == FT_Err_Invalid_Argument));
        assert(FT_ERR_NEQ(status, Invalid_Argument) == (base != FT_Err_Invalid_Argument));
        expect_text(xl_ft_error_info(status, 1), names[base]);
        expect_text(xl_ft_error_info(status, 0), messages[base]);
    }
#undef FT_ERR_PREFIX
    expect_text(xl_ft_error_info(-256, 1), NULL);
    expect_text(xl_ft_error_info(65536, 0), NULL);
    puts("FreeType checked 65536 status values against SDK");
    return 0;
}
