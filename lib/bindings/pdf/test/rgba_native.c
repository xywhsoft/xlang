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

static size_t released;
static void release_pixels(void *ptr)
{
    if (ptr) ++released;
    free(ptr);
}

#define free release_pixels
#define malloc allocate_pixels
#include "../native/pdf_resources.c"
#undef malloc
#undef free

static void indexed(void)
{
    void *out = &calls;
    size_t length = 7, bits = 8;
    calls = 0;
    assert(xl_pdf_pack_indices("", 0, 0, 1, 2, &out, &length, &bits) < 0);
    assert(!out && !length && !bits);
    assert(xl_pdf_pack_indices("x", 1, (size_t)-1, 2, 1, &out, &length, &bits) < 0);
    assert(xl_pdf_pack_indices("x", 1, 1, 1, 257, &out, &length, &bits) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, 1, 1, 3, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, (size_t)-1, 1, 1, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "AA", 2, NULL, 0, 1, 1, 1, 3, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 1, 1, 1, 1, 1, &out) < 0);
    assert(xl_pdf_indexed_rgba("x", 1, "A", 1, NULL, 0, 1, 2, 1, 1, &out) < 0);
    assert(!calls && !out);

    refuse = 1;
    assert(!xl_pdf_pack_indices("\0", 1, 1, 1, 1, &out, &length, &bits));
    assert(!xl_pdf_indexed_rgba("\0", 1, "A", 1, NULL, 0, 1, 1, 1, 1, &out));
    assert(calls == 2 && !out && !length && !bits && !released);
    refuse = 0;
    assert(xl_pdf_pack_indices("\0\2", 2, 2, 1, 2, &out, &length, &bits) < 0);
    assert(xl_pdf_indexed_rgba("\x20", 1, "A", 1, NULL, 0, 3, 1, 1, 1, &out) < 0);
    assert(!out && !length && !bits && released == 2);

    assert(xl_pdf_pack_indices("\2\0\1\0\1\2", 6, 3, 2, 3, &out, &length, &bits) == 1);
    assert(length == 2 && bits == 2 && !memcmp(out, "\x84\x18", 2));
    free(out);
    assert(xl_pdf_indexed_rgba("\x87", 1, "ABC", 3, "\0\1\2", 3, 3, 1, 2, 1, &out) == 1);
    assert(!memcmp(out, "CCC\0AAA\1BBB\2", 12));
    free(out);
}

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
    indexed();
    puts("PDF RGBA allocation and plane bounds ok");
    return 0;
}
