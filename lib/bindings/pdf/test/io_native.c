#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool fail_allocation;
static void *allocate(size_t size) { return fail_allocation ? NULL : malloc(size); }

#define malloc allocate
#include "../native/pdf_binding.c"
#undef malloc

typedef struct {
    unsigned holds, drops, calls, fail_at;
    bool reject;
    XlPdfIO *io;
} Tracker;

static bool retain(const void *user)
{
    Tracker *t = (Tracker *)user;
    if (t->reject) return false;
    t->holds++;
    return true;
}

static bool release(const void *user)
{
    Tracker *t = (Tracker *)user;
    assert(t->drops < t->holds);
    t->drops++;
    return true;
}

static int64_t write_part(const void *data, size_t length, void *user)
{
    Tracker *t = user;
    assert(t->holds == t->drops + 1);
    assert(xl_pdf_io_active(t->io) && !xl_pdf_io_finish(t->io));
    xbytesview view = {data, length};
    xbytesview part = xl_pdf_chunk_prefix(&view, 1024);
    assert(xl_pdf_chunk(&view).Size == length && part.Data == data && part.Size <= length);
    if (++t->calls == t->fail_at) return -1;
    return (int64_t)part.Size;
}

static int on_error(const char *name, const char *message, void *user)
{
    Tracker *t = user;
    assert(t->holds == t->drops + 1);
    assert(xl_pdf_io_active(t->io) && !xl_pdf_io_finish(t->io));
    assert(name && *name && message && *message);
    t->calls++;
    return 0;
}

static const XlPdfOwner owner = {.Hold = retain, .Drop = release};

static unsigned emit(unsigned failure)
{
    Tracker sink = {.fail_at = failure}, errors = {0};
    XlPdfIO *io = xl_pdf_io_create(write_part, &sink, &owner, on_error, &errors, &owner);
    assert(io);
    sink.io = errors.io = io;
    XlPdfDestination dest = {.version = "1.7", .title = "Stream"};
    XlPdfBoxes boxes = {.hasMedia = true, .media = {0, 0, 400, 600}};
    pdfio_file_t *file = xl_pdf_create_io(io, &boxes, &dest);
    assert(file && !xl_pdf_io_active(io));
    bool page = xl_pdf_text_page(file, 200, 300, "Lifetime");
    bool closed = xl_pdf_io_finish(io);
    if (failure) {
        assert(!closed && errors.calls == 1 && sink.calls == failure);
    } else {
        assert(page && closed && !errors.calls && sink.calls > 1);
    }
    assert(sink.holds == 1 && sink.drops == 1 && errors.holds == 1 && errors.drops == 1);
    return sink.calls;
}

static void compressed_failure(void)
{
    Tracker sink = {.fail_at = 1}, errors = {0};
    XlPdfIO *io = xl_pdf_io_create(write_part, &sink, &owner, on_error, &errors, &owner);
    assert(io);
    sink.io = errors.io = io;
    XlPdfDestination dest = {.version = "1.7", .title = "Deflate"};
    XlPdfBoxes boxes = {0};
    pdfio_file_t *file = xl_pdf_create_io(io, &boxes, &dest);
    assert(file);
    pdfio_obj_t *obj = pdfioFileCreateObj(file, pdfioDictCreate(file));
    assert(obj);
    pdfio_stream_t *st = pdfioObjCreateStream(obj, PDFIO_FILTER_FLATE);
    assert(st);
    // Incompressible input below the first deflate block, above the PDF output buffer.
    unsigned char data[12000];
    uint32_t state = 1;
    for (size_t i = 0; i < sizeof(data); i++) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        data[i] = (unsigned char)state;
    }
    assert(pdfioStreamWrite(st, data, sizeof(data)) && !sink.calls);
    assert(!pdfioStreamClose(st));
    assert(!xl_pdf_io_finish(io) && sink.calls == 1 && errors.calls == 1);
    assert(sink.holds == 1 && sink.drops == 1 && errors.holds == 1 && errors.drops == 1);
}

int main(void)
{
    Tracker sink = {0}, errors = {0};
    fail_allocation = true;
    assert(!xl_pdf_io_create(write_part, &sink, &owner, on_error, &errors, &owner));
    fail_allocation = false;
    assert(!sink.holds && !errors.holds);
    sink.reject = true;
    assert(!xl_pdf_io_create(write_part, &sink, &owner, on_error, &errors, &owner));
    assert(!sink.holds && !errors.holds);
    sink.reject = false;
    errors.reject = true;
    assert(!xl_pdf_io_create(write_part, &sink, &owner, on_error, &errors, &owner));
    assert(sink.holds == 1 && sink.drops == 1 && !errors.holds);
    errors.reject = false;
    errors.io = xl_pdf_io_create(NULL, NULL, NULL, on_error, &errors, &owner);
    assert(errors.io && !xl_pdf_open_io("pdf-io-missing/test.pdf", errors.io, NULL, NULL));
    assert(xl_pdf_io_diagnostics(errors.io) == 1);
    assert(xl_pdf_io_finish(errors.io));
    XlPdfIO *quiet = xl_pdf_io_create(NULL, NULL, NULL, NULL, NULL, NULL);
    assert(quiet && !xl_pdf_io_diagnostics(quiet));
    assert(!xl_pdf_open_io("pdf-io-missing/quiet.pdf", quiet, NULL, NULL));
    assert(xl_pdf_io_diagnostics(quiet) == 1);
    assert(!xl_pdf_io_failed(quiet) && xl_pdf_io_finish(quiet));
    assert(errors.calls == 1 && errors.holds == 1 && errors.drops == 1);

    compressed_failure();
    unsigned count = emit(0);
    for (unsigned failure = 1; failure <= count; ++failure) emit(failure);
    printf("PDF callback ownership, allocation rollback and %u short-write failures ok\n", count);
    return 0;
}
