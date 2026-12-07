#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool fail_allocation;

static void *fixture_malloc(size_t size)
{
    return fail_allocation ? NULL : malloc(size);
}

static void *fixture_calloc(size_t count, size_t size)
{
    return fail_allocation ? NULL : calloc(count, size);
}

#define malloc fixture_malloc
#define calloc fixture_calloc
#include "../native/pdf_fonts.c"
#undef calloc
#undef malloc

int main(int argc, char **argv)
{
    assert(argc == 3);
    FILE *font_file = fopen(argv[2], "rb");
    assert(font_file && !fseek(font_file, 0, SEEK_END));
    long font_length = ftell(font_file);
    assert(font_length > 90000 && !fseek(font_file, 0, SEEK_SET));
    size_t size = (size_t)font_length;
    unsigned char *input = malloc(size);
    assert(input && fread(input, 1, size, font_file) == size && !fclose(font_file));
    const unsigned char magic[] = {0, 1, 0, 0};
    assert(!memcmp(input, magic, sizeof(magic)));

    fail_allocation = true;
    assert(!xl_pdf_font_sources_create());
    fail_allocation = false;
    PdfFontSources *sources = xl_pdf_font_sources_create();
    assert(sources && !sources->first);
    pdfio_file_t *file = pdfioFileCreate(argv[1], "1.7", NULL, NULL, NULL, NULL);
    assert(file);
    size_t objects = pdfioFileGetNumObjs(file);
    assert(!xl_pdf_font_data(file, sources, input, SIZE_MAX, true));
    fail_allocation = true;
    assert(!xl_pdf_font_data(file, sources, input, size, true));
    assert(!sources->first && pdfioFileGetNumObjs(file) == objects);
    fail_allocation = false;

    pdfio_obj_t *font = xl_pdf_font_data(file, sources, input, size, true);
    assert(font && sources->first && !sources->first->next);
    assert(!memcmp(sources->first->data, input, size));
    memset(input, 0, size);
    free(input);
    assert(!memcmp(sources->first->data, magic, sizeof(magic)));
    assert(!strcmp(pdfioObjGetSubtype(font), "Type0"));
    assert(pdfioContentTextMeasure(font, "Open Sans", 12) > 30);
    assert(pdfioFileClose(file));
    xl_pdf_font_sources_destroy(sources);
    puts("PDF font native allocation and source lifetime ok");
    return 0;
}
