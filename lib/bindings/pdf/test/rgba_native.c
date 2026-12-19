#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int refuse;
static size_t calls;
static void *allocate_pixels(size_t size)
{
    ++calls;
    return refuse ? NULL : malloc(size);
}

#define malloc allocate_pixels
#include "../native/pdf_resources.c"
#undef malloc

int main(void)
{
    assert(!xl_pdf_pack_rgba(NULL, 1, NULL, 0, 1));
    assert(!xl_pdf_pack_rgba("", 0, NULL, 0, 1));
    assert(!xl_pdf_pack_rgba("abc", 3, "a", 1, 2));
    assert(!xl_pdf_pack_rgba("abc", 2, NULL, 0, 3));
    assert(!xl_pdf_pack_rgba("abc", 3, NULL, 1, 3));
    assert(!xl_pdf_pack_rgba("abc", 3, "ab", 2, 3));
    assert(!xl_pdf_pack_rgba("x", (size_t)INT_MAX / 4 + 1, NULL, 0, 1));
    assert(!calls);

    refuse = 1;
    assert(!xl_pdf_pack_rgba("xyz", 3, "w", 1, 3));
    assert(calls == 1);
    refuse = 0;
    unsigned char *copy = xl_pdf_pack_rgba("xyz", 3, "\0", 1, 3);
    assert(copy && !memcmp(copy, "xyz\0", 4));
    free(copy);
    copy = xl_pdf_pack_rgba("a\0", 2, NULL, 0, 1);
    assert(copy && !memcmp(copy, "aaa\xff\0\0\0\xff", 8));
    free(copy);
    assert(calls == 3);
    puts("PDF RGBA allocation and plane bounds ok");
    return 0;
}
