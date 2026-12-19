#include <math.h>
#include <string.h>
#include <pdfio-content.h>
#include "../include/pdf_bridge.h"
#include "../include/pdf_document_abi.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

static bool quiet_error(pdfio_file_t *file, const char *message, void *context)
{
    (void)file;
    (void)message;
    (void)context;
    return false;
}

XL_EXPORT pdfio_file_t *xl_pdf_open(const char *path)
{
    return pdfioFileOpen(path, NULL, NULL, quiet_error, NULL);
}

// PDFio borrows its callback data until pdfioFileClose finishes the trailer.
// The owning Document serializes access, including re-entry during callbacks.
struct XlPdfIO {
    pdfio_file_t *file;
    XlPdfWrite write;
    void *sink;
    XlPdfOwner write_owner;
    XlPdfError error;
    void *handler;
    XlPdfOwner error_owner;
    size_t diagnostics;
    bool active, failed, failure_reported;
};

static bool keep_callback(const XlPdfOwner *owner, void *user)
{
    return owner && user && owner->Hold && owner->Drop && owner->Hold(user);
}

XL_EXPORT XlPdfIO *xl_pdf_io_create(XlPdfWrite write, void *sink, const XlPdfOwner *write_owner,
                                    XlPdfError error, void *handler, const XlPdfOwner *error_owner)
{
    XlPdfIO *io = malloc(sizeof(*io));
    if (!io) return NULL;
    *io = (XlPdfIO){0};
    if (write) {
        if (!keep_callback(write_owner, sink)) {
            free(io);
            return NULL;
        }
        io->write = write;
        io->sink = sink;
        io->write_owner = *write_owner;
    }
    if (error) {
        if (!keep_callback(error_owner, handler)) {
            if (write) io->write_owner.Drop(sink);
            free(io);
            return NULL;
        }
        io->error = error;
        io->handler = handler;
        io->error_owner = *error_owner;
    }
    return io;
}

XL_EXPORT xbytesview xl_pdf_chunk(const xbytesview *data) { return *data; }
XL_EXPORT xbytesview xl_pdf_chunk_prefix(const xbytesview *data, size_t limit)
{
    return (xbytesview){data->Data, data->Size < limit ? data->Size : limit};
}
XL_EXPORT bool xl_pdf_io_active(XlPdfIO *io) { return io->active; }
XL_EXPORT bool xl_pdf_io_failed(XlPdfIO *io) { return io->failed; }
XL_EXPORT size_t xl_pdf_io_diagnostics(XlPdfIO *io) { return io->diagnostics; }

XL_EXPORT bool xl_pdf_io_finish(XlPdfIO *io)
{
    if (!io || io->active) return false;
    bool ok = !io->file || pdfioFileClose(io->file);
    ok = ok && !io->failed;
    if (io->write && !io->write_owner.Drop(io->sink)) ok = false;
    if (io->error && !io->error_owner.Drop(io->handler)) ok = false;
    free(io);
    return ok;
}

static bool report_error(pdfio_file_t *file, const char *message, void *data)
{
    XlPdfIO *io = data;
    if (!io) return false;
    // Token and stream reads can report EOF for a parse or decoder error.
    // Count diagnostics even without a handler, before any callback runs.
    io->diagnostics++;
    if (!io->error || io->active || io->failure_reported) return false;
    const char *name = pdfioFileGetName(file);
    io->active = true;
    int result = io->error(name ? name : "", message, io->handler);
    io->active = false;
    if (result < 0) io->failed = true;
    if (io->failed) io->failure_reported = true;
    return result > 0;
}

static ssize_t write_output(void *context, const void *data, size_t size)
{
    XlPdfIO *io = context;
    if (io->active || io->failed) return -1;
    // PDFio 1.6.6 treats any nonnegative return as a complete write.
    size_t done = 0;
    while (done < size) {
        io->active = true;
        int64_t count = io->write((const unsigned char *)data + done, size - done, io->sink);
        io->active = false;
        if (count <= 0 || (uint64_t)count > size - done) {
            io->failed = true;
            return -1;
        }
        done += (size_t)count;
    }
    return (ssize_t)size;
}

XL_EXPORT pdfio_file_t *xl_pdf_create_io(XlPdfIO *io, const XlPdfBoxes *boxes, const XlPdfDestination *dest)
{
    if (!boxes || !dest || (io && (io->file || io->active))) return NULL;
    XlPdfBoxes local = *boxes;
    pdfio_rect_t *media = local.hasMedia ? &local.media : NULL;
    pdfio_rect_t *crop = local.hasCrop ? &local.crop : NULL;
    pdfio_file_t *file;
    if (io && io->write) {
        file = pdfioFileCreateOutput(write_output, io, dest->version, media, crop, report_error, io);
    } else if (dest->path) {
        file = pdfioFileCreate(dest->path, dest->version, media, crop, report_error, io);
    } else {
        char path[4096];
        file = pdfioFileCreateTemporary(path, sizeof(path), dest->version, media, crop, report_error, io);
    }
    if (io) io->file = file;
    if (file && dest->title) pdfioFileSetTitle(file, dest->title);
    return file;
}

struct XlPdfPasswordAttempt {
    char value[33];
};

typedef struct {
    XlPdfPasswordProvider provider;
    void *context;
    XlPdfPasswordAttempt attempt;
    int number;
} PasswordRequest;

static void clear_password(XlPdfPasswordAttempt *attempt)
{
    volatile char *value = attempt->value;
    for (size_t i = 0; i < sizeof(attempt->value); ++i) value[i] = '\0';
}

XL_EXPORT void xl_pdf_password_assign(XlPdfPasswordAttempt *attempt, const char *password)
{
    /* The locked PDFio security handlers use at most 32 password bytes. */
    size_t length = 0;
    while (length < sizeof(attempt->value) - 1 && password[length] != '\0') ++length;
    memcpy(attempt->value, password, length);
    attempt->value[length] = '\0';
}

static const char *request_password(void *data, const char *filename)
{
    (void)filename;
    PasswordRequest *request = data;
    clear_password(&request->attempt);
    if (!request->provider(request->context, &request->attempt, ++request->number)) return NULL;
    return request->attempt.value;
}

XL_EXPORT pdfio_file_t *xl_pdf_open_with_password(const char *path, XlPdfPasswordProvider provider, void *context)
{
    return xl_pdf_open_io(path, NULL, provider, context);
}

XL_EXPORT pdfio_file_t *xl_pdf_open_io(const char *path, XlPdfIO *io, XlPdfPasswordProvider provider, void *context)
{
    if (io && (io->file || io->write || io->active)) return NULL;
    PasswordRequest request = {.provider = provider, .context = context};
    pdfio_file_t *file = pdfioFileOpen(path, provider ? request_password : NULL, &request, report_error, io);
    clear_password(&request.attempt);
    if (io) io->file = file;
    return file;
}

XL_EXPORT bool xl_pdf_set_permissions(pdfio_file_t *file, int permissions, int encryption,
                                      const XlPdfPasswords *passwords)
{
    return pdfioFileSetPermissions(file, permissions, (pdfio_encryption_t)encryption,
                                    passwords->owner, passwords->user);
}

XL_EXPORT int64_t xl_pdf_creation_date(pdfio_file_t *file) { return pdfioFileGetCreationDate(file); }
XL_EXPORT int64_t xl_pdf_modification_date(pdfio_file_t *file) { return pdfioFileGetModificationDate(file); }

static bool valid_metadata_date(int64_t seconds)
{
    if (seconds < 0 || seconds > INT64_C(253402300799) || (int64_t)(time_t)seconds != seconds) return false;
#ifdef _WIN32
    time_t timestamp = (time_t)seconds;
    struct tm utc;
    if (gmtime_s(&utc, &timestamp) != 0) return false;
#endif
    return true;
}

XL_EXPORT bool xl_pdf_set_creation_date(pdfio_file_t *file, int64_t seconds)
{
    if (!valid_metadata_date(seconds)) return false;
    pdfioFileSetCreationDate(file, (time_t)seconds);
    return true;
}

XL_EXPORT bool xl_pdf_set_modification_date(pdfio_file_t *file, int64_t seconds)
{
    if (!valid_metadata_date(seconds)) return false;
    pdfioFileSetModificationDate(file, (time_t)seconds);
    return true;
}

XL_EXPORT bool xl_pdf_set_language(pdfio_file_t *file, const char *language)
{
    /* PDFio's language setter borrows its input until the catalog is written. */
    const char *stored = pdfioStringCreate(file, language);
    if (!stored) return false;
    pdfioFileSetLanguage(file, stored);
    return pdfioFileGetLanguage(file) == stored;
}

XL_EXPORT pdfio_file_t *xl_pdf_create(const char *path, const char *title)
{
    pdfio_file_t *file = pdfioFileCreate(path, "1.7", NULL, NULL, quiet_error, NULL);
    if (file) pdfioFileSetTitle(file, title);
    return file;
}

XL_EXPORT int xl_pdf_close(pdfio_file_t *file) { return pdfioFileClose(file); }
XL_EXPORT size_t xl_pdf_pages(pdfio_file_t *file) { return pdfioFileGetNumPages(file); }
XL_EXPORT const char *xl_pdf_title(pdfio_file_t *file)
{
    const char *title = pdfioFileGetTitle(file);
    return title ? title : "";
}

XL_EXPORT const char *xl_pdf_version(pdfio_file_t *file) { return pdfioFileGetVersion(file); }

XL_EXPORT int xl_pdf_text_page(pdfio_file_t *file, double width, double height, const char *text)
{
    if (!isfinite(width) || !isfinite(height) || width <= 0 || height <= 0) return 0;
    pdfio_dict_t *dict = pdfioDictCreate(file);
    pdfio_obj_t *font = pdfioFileCreateFontObjFromBase(file, "Helvetica");
    if (!dict || !font) return 0;
    pdfio_rect_t media = {0, 0, width, height};
    if (!pdfioDictSetRect(dict, "MediaBox", &media) ||
        !pdfioDictSetRect(dict, "CropBox", &media) ||
        !pdfioPageDictAddFont(dict, "F1", font)) return 0;
    pdfio_stream_t *stream = pdfioFileCreatePage(file, dict);
    if (!stream) return 0;
    bool written = pdfioContentTextBegin(stream) &&
                   pdfioContentSetTextFont(stream, "F1", 12) &&
                   pdfioContentTextMoveTo(stream, 12, height - 18) &&
                   pdfioContentTextShow(stream, false, text) &&
                   pdfioContentTextEnd(stream);
    bool closed = pdfioStreamClose(stream);
    return written && closed;
}

XL_EXPORT double xl_pdf_extent(pdfio_file_t *file, size_t page_index, int vertical)
{
    pdfio_obj_t *page = pdfioFileGetPage(file, page_index);
    for (unsigned depth = 0; page && depth < 128; ++depth) {
        pdfio_dict_t *dict = pdfioObjGetDict(page);
        if (!dict) break;
        pdfio_rect_t rect;
        if (pdfioDictGetRect(dict, "MediaBox", &rect))
            return vertical ? rect.y2 - rect.y1 : rect.x2 - rect.x1;
        pdfio_obj_t *parent = pdfioDictGetObj(dict, "Parent");
        if (parent == page) break;
        page = parent;
    }
    return -1;
}

_Static_assert(PDFIO_VALTYPE_NONE == 0 && PDFIO_VALTYPE_ARRAY == 1 && PDFIO_VALTYPE_BINARY == 2 &&
               PDFIO_VALTYPE_BOOLEAN == 3 && PDFIO_VALTYPE_DATE == 4 && PDFIO_VALTYPE_DICT == 5 &&
               PDFIO_VALTYPE_INDIRECT == 6 && PDFIO_VALTYPE_NAME == 7 && PDFIO_VALTYPE_NULL == 8 &&
               PDFIO_VALTYPE_NUMBER == 9 && PDFIO_VALTYPE_STRING == 10, "PDF value type constants");
_Static_assert(PDFIO_ENCRYPTION_NONE == 0 && PDFIO_ENCRYPTION_RC4_40 == 1 &&
               PDFIO_ENCRYPTION_RC4_128 == 2 && PDFIO_ENCRYPTION_AES_128 == 3 &&
               PDFIO_ENCRYPTION_AES_256 == 4, "PDF encryption constants");
_Static_assert(PDFIO_PERMISSION_NONE == 0 && PDFIO_PERMISSION_PRINT == 0x0004 &&
               PDFIO_PERMISSION_MODIFY == 0x0008 && PDFIO_PERMISSION_COPY == 0x0010 &&
               PDFIO_PERMISSION_ANNOTATE == 0x0020 && PDFIO_PERMISSION_FORMS == 0x0100 &&
               PDFIO_PERMISSION_READING == 0x0200 && PDFIO_PERMISSION_ASSEMBLE == 0x0400 &&
               PDFIO_PERMISSION_PRINT_HIGH == 0x0800 && PDFIO_PERMISSION_ALL == -1, "PDF permission constants");
_Static_assert(sizeof(time_t) <= sizeof(int64_t) && (time_t)-1 < 0, "PDF dates fit signed 64 bits");

XL_EXPORT int xl_pdf_array_type(pdfio_array_t *array, size_t index) { return pdfioArrayGetType(array, index); }
XL_EXPORT int xl_pdf_dict_type(pdfio_dict_t *dict, const char *key) { return pdfioDictGetType(dict, key); }
XL_EXPORT int64_t xl_pdf_array_date(pdfio_array_t *array, size_t index) { return pdfioArrayGetDate(array, index); }
XL_EXPORT int64_t xl_pdf_dict_date(pdfio_dict_t *dict, const char *key) { return pdfioDictGetDate(dict, key); }

XL_EXPORT void xl_pdf_array_binary(pdfio_array_t *array, size_t index, xbytesview *out)
{
    size_t size = 0;
    const unsigned char *data = pdfioArrayGetBinary(array, index, &size);
    *out = (xbytesview){data, size};
}

XL_EXPORT void xl_pdf_dict_binary(pdfio_dict_t *dict, const char *key, xbytesview *out)
{
    size_t size = 0;
    const unsigned char *data = pdfioDictGetBinary(dict, key, &size);
    *out = (xbytesview){data, size};
}

XL_EXPORT int xl_pdf_dict_rect(pdfio_dict_t *dict, const char *key, double *x1, double *y1, double *x2, double *y2)
{
    pdfio_rect_t rect;
    if (!pdfioDictGetRect(dict, key, &rect)) return 0;
    *x1 = rect.x1;
    *y1 = rect.y1;
    *x2 = rect.x2;
    *y2 = rect.y2;
    return 1;
}

XL_EXPORT int xl_pdf_permissions(pdfio_file_t *file, int *encryption)
{
    pdfio_encryption_t native_encryption;
    int permissions = pdfioFileGetPermissions(file, &native_encryption);
    *encryption = native_encryption;
    return permissions;
}

typedef ssize_t (*PdfReader)(pdfio_stream_t *, void *, size_t);

static int stream_bytes(pdfio_stream_t *stream, size_t wanted, void **data, size_t *length, PdfReader reader)
{
    *data = NULL;
    *length = 0;
    if (!wanted) return 1;
    if (wanted > SIZE_MAX / 2) return 0;
    void *buffer = malloc(wanted);
    if (!buffer) return 0;
    ssize_t used = reader(stream, buffer, wanted);
    if (used <= 0) {
        free(buffer);
        return used == 0;
    }
    *data = buffer;
    *length = (size_t)used;
    return 1;
}

XL_EXPORT int xl_pdf_stream_read(pdfio_stream_t *stream, size_t wanted, void **data, size_t *length)
{
    return stream_bytes(stream, wanted, data, length, pdfioStreamRead);
}

XL_EXPORT int xl_pdf_stream_peek(pdfio_stream_t *stream, size_t wanted, void **data, size_t *length)
{
    return stream_bytes(stream, wanted, data, length, pdfioStreamPeek);
}

XL_EXPORT int xl_pdf_stream_token(pdfio_stream_t *stream, size_t capacity, void **data, size_t *length)
{
    *data = NULL;
    *length = 0;
    /* PDFio writes both bytes of << and >> before the string terminator. */
    if (capacity < 3 || capacity > SIZE_MAX / 2) return -1;
    char *buffer = malloc(capacity);
    if (!buffer) return -1;
    if (!pdfioStreamGetToken(stream, buffer, capacity)) {
        free(buffer);
        return 0;
    }
    *data = buffer;
    *length = strlen(buffer);
    return 1;
}

XL_EXPORT void xl_pdf_free_bytes(void *data) { free(data); }
