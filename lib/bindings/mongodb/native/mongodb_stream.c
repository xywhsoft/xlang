#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#ifndef _WIN32
#include <sys/types.h>
#endif
#include <stdio.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#endif

/* Open in the same CRT that will read and close the stream. In particular
 * the Windows driver uses narrow paths for its own file constructors. */
static FILE *mongo_stream_open(const char *path)
{
#ifdef _WIN32
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = length > 0 ? malloc((size_t)length * sizeof(*wide)) : NULL;
    FILE *file = NULL;
    if (wide && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length))
        file = _wfopen(wide, L"rb");
    free(wide);
    return file;
#else
    return fopen(path, "rb");
#endif
}

static bool mongo_stream_position(FILE *file, int64_t offset)
{
#ifdef _WIN32
    return _fseeki64(file, 0, SEEK_END) == 0 && _ftelli64(file) >= offset &&
           _fseeki64(file, offset, SEEK_SET) == 0;
#else
    return fseeko(file, 0, SEEK_END) == 0 && ftello(file) >= offset &&
           fseeko(file, offset, SEEK_SET) == 0;
#endif
}

typedef struct {
    bson_reader_t *reader;
    FILE *file;
    uint8_t *owned;
    XlBsonRead read;
    void *user;
    int64_t received, consumed;
    int limit, error;
    uint32_t remaining;
    unsigned prefix;
    uint8_t length[4];
} MongoBsonInput;

API void xl_bson_reader_close(void *handle)
{
    MongoBsonInput *input = handle;
    if (!input) return;
    if (input->reader) bson_reader_destroy(input->reader);
    if (input->file) fclose(input->file);
    free(input->owned);
    free(input);
}

API void *xl_bson_reader_open(xbytesview bytes, int streaming, int limit)
{
    if (limit < 5 || limit > (1 << 30) || bytes.Size > INT_MAX ||
        (bytes.Size && (!bytes.Data || streaming))) return NULL;
    MongoBsonInput *input = calloc(1, sizeof(*input));
    if (!input) return NULL;
    input->limit = limit;
    if (streaming) return input;
    input->owned = malloc(bytes.Size ? bytes.Size : 1);
    if (!input->owned) goto fail;
    if (bytes.Size) memcpy(input->owned, bytes.Data, bytes.Size);
    input->reader = bson_reader_new_from_data(input->owned, bytes.Size);
    if (!input->reader) goto fail;
    input->received = (int64_t)bytes.Size;
    return input;
fail:
    xl_bson_reader_close(input);
    return NULL;
}

/* Keep the length-gated read callback for files too. The raw libbson file
 * constructor lets each record choose the allocation size before validation. */
API void *xl_bson_reader_file(const char *path, int limit, int64_t offset)
{
    if (!path || !*path || offset < 0) return NULL;
    xbytesview empty = {0};
    MongoBsonInput *input = xl_bson_reader_open(empty, 1, limit);
    if (!input) return NULL;
    input->file = mongo_stream_open(path);
    if (!input->file || !mongo_stream_position(input->file, offset)) {
        xl_bson_reader_close(input);
        return NULL;
    }
    input->received = input->consumed = offset;
    return input;
}

API int xl_bson_input_copy(void *buffer, int capacity, xbytesview bytes)
{
    if (capacity < 0 || bytes.Size > (size_t)capacity ||
        (bytes.Size && (!bytes.Data || !buffer))) return -1;
    if (bytes.Size) memcpy(buffer, bytes.Data, bytes.Size);
    return (int)bytes.Size;
}

/* Read the length prefix separately. Do not allow an unbounded declared
 * length to drive libbson's doubling buffer, even on one-byte fragments. */
static ssize_t mongo_stream_fill(void *handle, void *data, size_t length)
{
    MongoBsonInput *input = handle;
    size_t wanted = input->remaining ? input->remaining : 4 - input->prefix;
    if (length > wanted) length = wanted;
    int got;
    if (input->file) {
        got = (int)fread(data, 1, length, input->file);
        if (!got && ferror(input->file)) {
            input->error = -6;
            return -1;
        }
    } else {
        got = input->read(input->user, data, (int)length);
    }
    if (got < 0 || (size_t)got > length || input->received > INT64_MAX - got) {
        input->error = -3;
        return -1;
    }
    if (!got) return 0;
    input->received += got;
    if (input->remaining) {
        input->remaining -= (unsigned)got;
    } else {
        memcpy(input->length + input->prefix, data, (size_t)got);
        input->prefix += (unsigned)got;
        if (input->prefix == 4) {
            uint32_t size;
            memcpy(&size, input->length, 4);
            size = BSON_UINT32_FROM_LE(size);
            if (size < 5 || size > (uint32_t)input->limit) {
                input->error = size < 5 ? -1 : -2;
                return -1;
            }
            input->remaining = size - 4;
            input->prefix = 0;
        }
    }
    return got;
}

API int xl_bson_reader_next(void *handle, void *target, XlBsonRead read, void *user)
{
    MongoBsonInput *input = handle;
    if (input->error) return input->error;
    if (!input->owned && !input->file && !read) return -3;
    // bson_reader_new_from_handle reads immediately. Bind the synchronous
    // callback before constructing the reader and forget it on every return.
    input->read = read;
    input->user = user;
    if (!input->reader)
        input->reader = bson_reader_new_from_handle(input, mongo_stream_fill, NULL);
    bool eof = false;
    const bson_t *doc = input->reader ? bson_reader_read(input->reader, &eof) : NULL;
    input->read = NULL;
    input->user = NULL;
    if (input->error) return input->error;
    if (!doc) {
        if (eof && input->received == input->consumed) return 0;
        return input->error = eof ? -4 : -1;
    }
    if (doc->len > (uint32_t)input->limit) return input->error = -2;
    if (!bson_validate(doc, BSON_VALIDATE_UTF8 | BSON_VALIDATE_UTF8_ALLOW_NULL, NULL)) return input->error = -1;
    if (!bson_concat(target, doc)) return input->error = -5;
    input->consumed += doc->len;
    return 1;
}

API int64_t xl_bson_reader_tell(void *handle)
{
    MongoBsonInput *input = handle;
    // off_t may be 32-bit. Keep the last complete, validated byte offset on failure.
    if (!input->file && input->reader && !input->error && input->consumed <= INT_MAX)
        return (int64_t)bson_reader_tell(input->reader);
    return input->consumed;
}

API bool xl_bson_reader_reset(void *handle)
{
    MongoBsonInput *input = handle;
    if (!input->owned) return false;
    bson_reader_reset(input->reader);
    input->consumed = 0;
    input->error = 0;
    return true;
}

typedef struct {
    bson_json_reader_t *reader;
    char *owned;
    size_t size;
    int capacity;
    XlBsonRead read;
    void *user;
    bool bad_chunk, eof;
    bson_error_t error;
#ifdef _WIN32
    FILE *file;
#endif
} MongoJsonInput;

/* The producer pointer survives across reads, but the xlang closure is
 * bound only for one synchronous bson_json_reader_read call. */
static ssize_t BSON_CALL mongo_json_fill(void *handle, uint8_t *buffer, size_t count)
{
    MongoJsonInput *input = handle;
    if (input->eof) return 0;
    if (!input->read || count > INT_MAX) return -1;
    int got = input->read(input->user, buffer, (int)count);
    if (got < 0 || (size_t)got > count) {
        input->bad_chunk = true;
        return -1;
    }
    if (!got) input->eof = true;
    return got;
}

API void xl_json_reader_close(void *handle)
{
    MongoJsonInput *input = handle;
    if (!input) return;
    if (input->reader) bson_json_reader_destroy(input->reader);
#ifdef _WIN32
    if (input->file) fclose(input->file);
#endif
    free(input->owned);
    free(input);
}

API bool xl_json_reader_reset(void *handle)
{
    MongoJsonInput *input = handle;
    if (!input || !input->owned) return false;
    // Ingest alone would leave the parser and any read-ahead bytes intact.
    bson_json_reader_t *reader = bson_json_data_reader_new(true, (size_t)input->capacity);
    if (!reader) return false;
    bson_json_data_reader_ingest(reader, (const uint8_t *)input->owned, input->size);
    if (input->reader) bson_json_reader_destroy(input->reader);
    input->reader = reader;
    memset(&input->error, 0, sizeof(input->error));
    return true;
}

API void *xl_json_reader_open(const char *text, size_t size, bool streaming, int capacity)
{
    if (capacity < 1 || capacity > 16777216 || size > INT_MAX || (size && (!text || streaming))) return NULL;
    MongoJsonInput *input = calloc(1, sizeof(*input));
    if (!input) return NULL;
    input->capacity = capacity;
    if (streaming) {
        input->reader = bson_json_reader_new(input, mongo_json_fill, NULL, true, (size_t)capacity);
    } else {
        input->owned = malloc(size ? size : 1);
        if (input->owned) {
            if (size) memcpy(input->owned, text, size);
            input->size = size;
            xl_json_reader_reset(input);
        }
    }
    if (input->reader) return input;
    xl_json_reader_close(input);
    return NULL;
}

#ifdef _WIN32
static ssize_t BSON_CALL mongo_json_file_read(void *handle, uint8_t *buffer, size_t count)
{
    FILE *file = handle;
    size_t read = fread(buffer, 1, count, file);
    return !read && ferror(file) ? -1 : (ssize_t)read;
}
#endif

API void *xl_json_reader_file(const char *path)
{
    if (!path || !*path) return NULL;
    MongoJsonInput *input = calloc(1, sizeof(*input));
    if (!input) return NULL;
#ifdef _WIN32
    // The pinned Windows driver uses narrow _sopen_s. Open Unicode paths
    // locally, without sharing a CRT file descriptor with another DLL.
    const unsigned char *p = (const unsigned char *)path;
    while (*p && *p < 128) ++p;
    if (*p) {
        input->file = mongo_stream_open(path);
        if (input->file)
            input->reader = bson_json_reader_new(input->file, mongo_json_file_read, NULL, true, 0);
    } else
#endif
    {
        input->reader = bson_json_reader_new_from_file(path, &input->error);
    }
    if (input->reader) return input;
    xl_json_reader_close(input);
    return NULL;
}

API int xl_json_reader_next(void *handle, void *target, XlBsonRead read, void *user)
{
    MongoJsonInput *input = handle;
    if (!input || !target || input->error.domain) return -1;
    input->read = read;
    input->user = user;
    int status = bson_json_reader_read(input->reader, target, &input->error);
    input->read = NULL;
    input->user = NULL;
    if (input->bad_chunk) return -2;
    if (status < 0 && input->error.code == BSON_JSON_ERROR_READ_CB_FAILURE) return -3;
    return status;
}

API const char *xl_json_reader_message(void *handle)
{
    return ((MongoJsonInput *)handle)->error.message;
}

API void xl_json_reader_codes(void *handle, unsigned int *domain, unsigned int *code)
{
    MongoJsonInput *input = handle;
    *domain = input->error.domain;
    *code = input->error.code;
}

typedef struct {
    bson_writer_t *writer;
    uint8_t *buffer;
    size_t capacity, offset;
} MongoBsonOutput;

API void xl_bson_writer_close(void *handle)
{
    MongoBsonOutput *output = handle;
    if (!output) return;
    if (output->writer) bson_writer_destroy(output->writer);
    free(output->buffer);
    free(output);
}

API void *xl_bson_writer_open(int capacity, xbytesview prefix)
{
    if (capacity < 5 || prefix.Size > (size_t)capacity || (prefix.Size && !prefix.Data)) return NULL;
    MongoBsonOutput *output = calloc(1, sizeof(*output));
    if (!output) return NULL;
    output->buffer = malloc((size_t)capacity);
    if (!output->buffer) goto fail;
    output->capacity = (size_t)capacity;
    output->offset = prefix.Size;
    if (prefix.Size) memcpy(output->buffer, prefix.Data, prefix.Size);
    // A fixed buffer avoids libbson's infallible realloc contract.
    output->writer = bson_writer_new(&output->buffer, &output->capacity, output->offset, NULL, NULL);
    if (output->writer) return output;
fail:
    xl_bson_writer_close(output);
    return NULL;
}

API bool xl_bson_writer_append(void *handle, void *source)
{
    MongoBsonOutput *output = handle;
    const bson_t *doc = source;
    size_t offset = bson_writer_get_length(output->writer);
    bson_t *slot;
    if (!bson_writer_begin(output->writer, &slot)) return false;
    if (doc->len > output->capacity - offset || !bson_concat(slot, doc)) {
        bson_writer_rollback(output->writer);
        return false;
    }
    bson_writer_end(output->writer);
    return true;
}

API int xl_bson_writer_length(void *handle)
{
    return (int)bson_writer_get_length(((MongoBsonOutput *)handle)->writer);
}

API xbytesview xl_bson_writer_view(void *handle)
{
    MongoBsonOutput *output = handle;
    return (xbytesview){output->buffer, bson_writer_get_length(output->writer)};
}

API bool xl_bson_writer_reset(void *handle)
{
    MongoBsonOutput *output = handle;
    bson_writer_t *next = bson_writer_new(&output->buffer, &output->capacity, output->offset, NULL, NULL);
    if (!next) return false;
    bson_writer_destroy(output->writer);
    output->writer = next;
    return true;
}
