#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

static bool out_of_memory;
static void *fixture_malloc(size_t size);

#define malloc fixture_malloc
#define pdfioContentTextShowJustified fixture_justify
#include "../native/pdf_content.c"
#undef pdfioContentTextShowJustified
#undef malloc

static size_t allocations;
static size_t calls;
static bool writer_succeeds = true;
static const char *const *expected_table;

static void *fixture_malloc(size_t size)
{
    ++allocations;
    return out_of_memory ? NULL : malloc(size);
}

bool fixture_justify(pdfio_stream_t *stream, bool unicode, size_t count,
                     const double *offsets, const char *const *fragments)
{
    assert(!stream && unicode);
    ++calls;
    if (expected_table) assert(fragments == expected_table);
    for (size_t index = 0; index < count; ++index) {
        assert(fragments[index]);
        assert(offsets[index] == (double)index);
    }
    return writer_succeeds;
}

int main(void)
{
    double offsets[40];
    const char *fragments[40];
    for (size_t i = 0; i < 40; ++i) {
        offsets[i] = (double)i;
        fragments[i] = "fragment";
    }
    expected_table = fragments;
    assert(xl_pdf_text_justified(NULL, true, offsets, fragments, 40) == 1);
    assert(calls == 1 && allocations == 0);

    expected_table = NULL;
    fragments[2] = NULL;
    assert(xl_pdf_text_justified(NULL, true, offsets, fragments, 4) == 1);
    assert(calls == 2 && allocations == 0 && fragments[2] == NULL);
    out_of_memory = true;
    assert(xl_pdf_text_justified(NULL, true, offsets, fragments, 40) == -1);
    assert(calls == 2 && allocations == 1);
    out_of_memory = false;
    writer_succeeds = false;
    assert(xl_pdf_text_justified(NULL, true, offsets, fragments, 40) == 0);
    assert(calls == 3 && allocations == 2 && fragments[2] == NULL);
    writer_succeeds = true;
    assert(xl_pdf_text_justified(NULL, true, NULL, NULL, 0) == 1);
    assert(calls == 4 && allocations == 2);
    puts("PDF justified text native allocation and result boundaries ok");
    return 0;
}
