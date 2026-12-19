#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#include <limits.h>

typedef struct {
    bson_reader_t *reader;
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
    int got = input->read(input->user, data, (int)length);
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
    if (!input->owned && !read) return -3;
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
    if (input->reader && !input->error && input->consumed <= INT_MAX)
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
