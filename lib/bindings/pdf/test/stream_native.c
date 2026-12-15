#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool fail_allocation;
static void *fixture_alloc(size_t size);

#define malloc fixture_alloc
#include "../native/pdf_binding.c"
#undef malloc

static void *fixture_alloc(size_t size)
{
    return fail_allocation ? NULL : malloc(size);
}

static unsigned read_calls;
static ssize_t next_result;

static ssize_t fixture_reader(pdfio_stream_t *stream, void *data, size_t wanted)
{
    assert(!stream);
    assert(wanted == 8);
    read_calls++;
    if (next_result > 0) memcpy(data, "a\0b", 3);
    return next_result;
}

int main(void)
{
    char sentinel;
    void *data = &sentinel;
    size_t size = 99;
    fail_allocation = true;
    assert(xl_pdf_stream_token(NULL, 8, &data, &size) == -1 && !data && !size);
    assert(!stream_bytes(NULL, 8, &data, &size, fixture_reader));
    assert(!data && !size && !read_calls);
    assert(stream_bytes(NULL, 0, &data, &size, fixture_reader));
    assert(!data && !size && !read_calls);
    fail_allocation = false;
    assert(xl_pdf_stream_token(NULL, 2, &data, &size) == -1 && !data && !size);
    assert(xl_pdf_stream_token(NULL, SIZE_MAX, &data, &size) == -1 && !data && !size);
    assert(xl_pdf_stream_token(NULL, 3, &data, &size) == 0 && !data && !size);
    assert(!stream_bytes(NULL, SIZE_MAX, &data, &size, fixture_reader));
    assert(!data && !size && !read_calls);

    next_result = -1;
    assert(!stream_bytes(NULL, 8, &data, &size, fixture_reader));
    assert(!data && !size && read_calls == 1);
    next_result = 0;
    assert(stream_bytes(NULL, 8, &data, &size, fixture_reader));
    assert(!data && !size && read_calls == 2);
    next_result = 3;
    assert(stream_bytes(NULL, 8, &data, &size, fixture_reader));
    assert(data && size == 3 && read_calls == 3 && !memcmp(data, "a\0b", size));
    xl_pdf_free_bytes(data);
    puts("PDF stream allocation and native result boundaries ok");
    return 0;
}
