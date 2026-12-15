/* Link the prepared PDFio objects with GNU ld --wrap for the four allocators.
   Arguments are the two source files from copying.xl and a scratch output. */
#include <pdfio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static size_t ordinal, fail_at;
static bool inject;

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
char *__real_strdup(const char *);

static bool fail(void)
{
    return inject && ++ordinal == fail_at;
}

void *__wrap_malloc(size_t bytes) { return fail() ? NULL : __real_malloc(bytes); }
void *__wrap_calloc(size_t n, size_t bytes) { return fail() ? NULL : __real_calloc(n, bytes); }
void *__wrap_realloc(void *old, size_t bytes) { return fail() ? NULL : __real_realloc(old, bytes); }
char *__wrap_strdup(const char *value) { return fail() ? NULL : __real_strdup(value); }

static bool quiet(pdfio_file_t *file, const char *message, void *data)
{
    (void)file;
    (void)message;
    (void)data;
    return false;
}

static size_t copy_page(pdfio_obj_t *page, const char *path, size_t failure)
{
    pdfio_file_t *file = pdfioFileCreate(path, "1.7", NULL, NULL, quiet, NULL);
    assert(file);
    ordinal = 0;
    fail_at = failure;
    inject = true;
    bool copied = pdfioPageCopy(file, page);
    inject = false;
    if (copied != (failure == 0)) {
        fprintf(stderr, "Unexpected copy result at allocation %zu of %zu\n", failure, ordinal);
        abort();
    }
    assert(pdfioFileGetNumPages(file) == (size_t)copied);
    bool closed = pdfioFileClose(file);
    assert(!copied || closed);
    return ordinal;
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    pdfio_file_t *source = pdfioFileOpen(argv[1], NULL, NULL, quiet, NULL);
    assert(source);
    pdfio_obj_t *page = pdfioFileGetPage(source, 0);
    assert(page);
    // Warm lazy source objects before targeting destination allocations.
    copy_page(page, argv[3], 0);
    size_t count = copy_page(page, argv[3], 0);
    assert(count > 0);
    for (size_t i = 1; i <= count; i++)
        copy_page(page, argv[3], i);
    assert(pdfioFileClose(source));

    source = pdfioFileOpen(argv[2], NULL, NULL, quiet, NULL);
    pdfio_file_t *out = pdfioFileCreate(argv[3], "1.7", NULL, NULL, quiet, NULL);
    assert(source && out);
    assert(!pdfioPageCopy(out, pdfioFileGetPage(source, 0)));
    assert(pdfioFileGetNumPages(out) == 0);
    assert(pdfioFileClose(source));
    pdfioFileClose(out);
    printf("PDF copy detected truncated input and %zu allocation failures\n", count);
    return 0;
}
