/* Independent C counterpart of test/format.xl. Build against the prepared
   PDFio SDK. On Linux, -DPDF_FORMAT_ALLOC_TEST and -Wl,--wrap=strdup also
   test individual failures retaining keys, values and formatted strings. */
#include <pdfio-content.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef PDF_FORMAT_ALLOC_TEST
static unsigned fail_at;
char *__real_strdup(const char *text);
char *__wrap_strdup(const char *text)
{
    return fail_at && --fail_at == 0 ? NULL : __real_strdup(text);
}
#endif

static void fields(pdfio_file_t *file, pdfio_dict_t *properties)
{
#ifdef PDF_FORMAT_ALLOC_TEST
    fail_at = 1;
    assert(!pdfioStringCreatef(file, "unavailable-%d", 5) && !fail_at);
    for (unsigned i = 1; i <= 2; ++i) {
        fail_at = i;
        assert(!pdfioDictSetStringf(properties, "NotAdded", "%s", "unavailable") && !fail_at);
        assert(!pdfioDictGetString(properties, "NotAdded"));
    }
#else
    (void)file;
#endif
    for (int index = 0; index < 32; ++index) {
        char key[32];
        snprintf(key, sizeof(key), "Field%d", index);
        assert(pdfioDictSetStringf(properties, key, "%s %02d", "entry", index));
        memset(key, 0, sizeof(key));
        assert(pdfioDictGetString(properties, "Field0"));
    }
    assert(pdfioDictSetStringf(properties, "Field0", "%04X-%lld", 239u, 4294967299LL));
}

int main(int argc, char **argv)
{
    assert(argc == 2 && !strcmp(PDFIO_VERSION, "1.6.6"));
    pdfio_file_t *file = pdfioFileCreate(argv[1], "1.7", NULL, NULL, NULL, NULL);
    assert(file);
    /* Reject a mismatched runtime before exercising the long literal. */
    char key[] = "OriginalKey";
    pdfio_dict_t *probe = pdfioDictCreate(file);
    assert(probe && pdfioDictSetStringf(probe, key, "%s", "value"));
    key[0] = 'X';
    if (!pdfioDictGetString(probe, "OriginalKey")) {
        pdfioFileClose(file);
        fputs("PDFio format patch missing. Build the SDK with tools/prepare_pdfio_sdk.py.\n", stderr);
        return 1;
    }
    pdfio_dict_t *properties = pdfioDictCreate(file);
    assert(properties);
    fields(file, properties);
    const char *title = pdfioStringCreatef(file, "%s %06d %*.*f %%", "编号", 57, 5, 2, 3.5);
    assert(title && !strcmp(title, "编号 000057  3.50 %"));
    assert(pdfioStringCreate(file, title) == title);
    pdfioFileSetTitle(file, title);
    pdfio_obj_t *payload = pdfioFileCreateObj(file, pdfioDictCreate(file));
    assert(payload);
    pdfio_stream_t *raw = pdfioObjCreateStream(payload, PDFIO_FILTER_NONE);
    assert(raw);
    assert(pdfioStreamPrintf(raw, "%H|%N|%S|%%|%.6f|%lld|%c\n",
                            "<x&>", "A #B", "p(1)\\\n", 2.5, 4294967299LL, 90));
    char literal[8201];
    memset(literal, 'x', sizeof(literal) - 1);
    literal[sizeof(literal) - 1] = 0;
    assert(pdfioStreamPrintf(raw, literal));
    assert(!pdfioStreamPrintf(raw, "%*d %s", 1023, 1, "tail"));
    assert(pdfioStreamClose(raw));
    assert(pdfioDictSetObj(properties, "Payload", payload));
    assert(pdfioPageDictAddFont(properties, "F1", pdfioFileCreateFontObjFromBase(file, "Helvetica")));
    pdfio_stream_t *page = pdfioFileCreatePage(file, properties);
    assert(page);
    assert(pdfioContentTextBegin(page));
    assert(pdfioContentSetTextFont(page, "F1", 12));
    assert(pdfioContentSetTextLeading(page, 14));
    assert(pdfioContentTextMoveTo(page, 20, 400));
    assert(pdfioContentTextShowf(page, false, "%s (%d)", "First", 7));
    assert(pdfioContentTextNewLineShowf(page, 1.5, 0.25, false, "%.2f", 2.5));
    assert(pdfioContentTextNewLineShowf(page, 0, 0, false, "Last %%"));
    assert(pdfioContentTextEnd(page) && pdfioStreamClose(page));
    assert(pdfioFileClose(file));
    puts("PDF native formatting reference ok");
    return 0;
}
