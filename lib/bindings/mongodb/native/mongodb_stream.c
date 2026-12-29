#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#ifndef _WIN32
#include <sys/types.h>
#include <unistd.h>
#endif
#include <stdio.h>
#include <errno.h>
#include <limits.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <share.h>
#endif
#include <fcntl.h>
#include <sys/stat.h>

/* Open in the same CRT that will read and close the stream. In particular
 * the Windows driver uses narrow paths for its own file constructors. */
#ifdef _WIN32
static wchar_t *mongo_stream_path(const char *path)
{
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = length > 0 ? malloc((size_t)length * sizeof(*wide)) : NULL;
    if (!wide || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, length))
        return wide;
    free(wide);
    return NULL;
}
#endif

static FILE *mongo_stream_open(const char *path)
{
#ifdef _WIN32
    wchar_t *wide = mongo_stream_path(path);
    if (!wide) {
        errno = EINVAL;
        return NULL;
    }
    FILE *file = _wfopen(wide, L"rb");
    int saved = errno;
    free(wide);
    errno = saved;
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

/* The duplicate shares the current position. Never change the original's
 * text mode, and never put stdio read-ahead in front of the BSON size gate. */
#if defined(_WIN32) && (defined(_UCRT) || defined(_MSC_VER))
static void __cdecl mongo_invalid_fd(const wchar_t *expr, const wchar_t *func,
                                     const wchar_t *file, unsigned line, uintptr_t reserved)
{
    (void)expr; (void)func; (void)file; (void)line; (void)reserved;
}
#endif

static int mongo_input_copy_fd(int fd)
{
    if (fd < 0) return -1;
#ifdef _WIN32
#if defined(_UCRT) || defined(_MSC_VER)
    _invalid_parameter_handler old = _set_thread_local_invalid_parameter_handler(mongo_invalid_fd);
#endif
    int copy = _dup(fd);
#if defined(_UCRT) || defined(_MSC_VER)
    _set_thread_local_invalid_parameter_handler(old);
#endif
    if (copy >= 0 && _setmode(copy, _O_BINARY) < 0) {
        _close(copy);
        return -1;
    }
    return copy;
#else
    int flags = fcntl(fd, F_GETFL);
    /* The driver's JSON input loops on EAGAIN. Only accept blocking input. */
    if (flags < 0 || (flags & O_NONBLOCK) || (flags & O_ACCMODE) == O_WRONLY) return -1;
    return fcntl(fd, F_DUPFD_CLOEXEC, 0);
#endif
}

static void mongo_input_close_fd(int fd)
{
#ifdef _WIN32
    _close(fd);
#else
    close(fd);
#endif
}

static ssize_t BSON_CALL mongo_input_read_fd(void *context, uint8_t *buffer, size_t count)
{
    int fd = *(int *)context;
    ssize_t got;
    do {
#ifdef _WIN32
        got = _read(fd, buffer, (unsigned int)count);
#else
        got = read(fd, buffer, count);
#endif
    } while (got < 0 && errno == EINTR);
    return got;
}

/* The working descriptor is always a private binary duplicate. A transfer
 * keeps the original open until reader destruction and commits only after
 * the full constructor succeeds. Other constructors leave taken false. */
typedef struct {
    int fd;
    bool taken;
} MongoInputSource;

typedef struct {
    bson_reader_t *reader;
    FILE *guard;
    bool driver_file;
    MongoInputSource source;
    FILE *file;
    int fd;
    uint8_t *owned;
    XlBsonRead read;
    void *user;
    int64_t received, consumed;
    int limit, error;
    uint32_t remaining;
    unsigned prefix;
    uint8_t length[4];
} MongoBsonInput;

/* libbson borrows this state. Retire only the owned native stream, including
 * the duplicated descriptor. Managed functions stay outside this destructor. */
static void mongo_stream_release(void *handle)
{
    MongoBsonInput *input = handle;
    if (input->fd >= 0) mongo_input_close_fd(input->fd);
    if (input->file) fclose(input->file);
    input->fd = -1;
    input->file = NULL;
}

API void xl_bson_reader_close(void *handle)
{
    MongoBsonInput *input = handle;
    if (!input) return;
    if (input->reader) bson_reader_destroy(input->reader);
    else mongo_stream_release(input); /* never read, or construction failed */
    if (input->guard) fclose(input->guard);
    if (input->source.taken) mongo_input_close_fd(input->source.fd);
    free(input->owned);
    free(input);
}

API void *xl_bson_reader_open(xbytesview bytes, int streaming, int limit)
{
    if (limit < 5 || limit > (1 << 30) || bytes.Size > INT_MAX ||
        (bytes.Size && (!bytes.Data || streaming))) return NULL;
    MongoBsonInput *input = calloc(1, sizeof(*input));
    if (!input) return NULL;
    input->fd = -1;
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
static void mongo_file_error(bson_error_t *error, int number)
{
    char text[BSON_ERROR_BUFFER_SIZE] = {0};
    const char *message = number ? bson_strerror_r(number, text, sizeof(text)) : NULL;
    if (!message || !*message || !bson_utf8_validate(message, strlen(message), false))
        message = "Cannot open input file";
    bson_set_error(error, BSON_ERROR_READER, BSON_ERROR_READER_BADFD, "%s", message);
}

/* Copy the diagnostic before the reader and its library-owned storage go
 * away. Return a byte count, never a pointer into the stack or the CRT. */
static int mongo_file_result(const bson_error_t *error, char *buffer, size_t capacity,
                              unsigned int *domain, unsigned int *code)
{
    size_t size = strlen(error->message);
    if (size > capacity) size = capacity;
    if (!buffer) size = 0;
    if (size) memcpy(buffer, error->message, size);
    *domain = error->domain;
    *code = error->code;
    return (int)size;
}

static void *mongo_bson_file(const char *path, int limit, int64_t offset, bson_error_t *error)
{
    bson_error_reset(error);
    if (!path || !*path || offset < 0) return NULL;
    xbytesview empty = {0};
    MongoBsonInput *input = xl_bson_reader_open(empty, 1, limit);
    if (!input) return NULL;
    input->file = mongo_stream_open(path);
    if (!input->file) {
        mongo_file_error(error, errno);
    } else if (!mongo_stream_position(input->file, offset)) {
        bson_set_error(error, BSON_ERROR_READER, BSON_ERROR_READER_BADFD, "Cannot position BSON input file");
    } else {
        // Both counters use absolute file offsets, including before the
        // first read and when positioning directly at EOF.
        input->received = input->consumed = offset;
        return input;
    }
    xl_bson_reader_close(input);
    return NULL;
}

API void *xl_bson_reader_file(const char *path, int limit, int64_t offset)
{
    return mongo_bson_file(path, limit, offset, NULL);
}

API int xl_bson_reader_file_status(const char *path, int limit, int64_t offset,
                                   char *buffer, size_t capacity, void **reader,
                                   unsigned int *domain, unsigned int *code)
{
    bson_error_t error;
    *reader = mongo_bson_file(path, limit, offset, &error);
    return mongo_file_result(&error, buffer, capacity, domain, code);
}

/* Immutable exports only. Check each frame boundary before allowing the
 * native reader to prefetch. Validation of the BSON fields remains in next(). */
static int mongo_archive_frames(FILE *file, int limit, int64_t *records, int64_t *length)
{
#ifdef _WIN32
    struct _stat64 info;
    if (_fstat64(_fileno(file), &info) || (info.st_mode & _S_IFMT) != _S_IFREG) return -6;
#else
    struct stat info;
    if (fstat(fileno(file), &info) || !S_ISREG(info.st_mode)) return -6;
#endif
    int64_t end = info.st_size, pos = 0, count = 0;
    if (end < 0) return -6;
    while (pos < end) {
        uint8_t bytes[4];
        if (end - pos < 4) return -4;
        if (fread(bytes, 1, 4, file) != 4) return ferror(file) ? -6 : -4;
        uint32_t n = (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
                     (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
        if (n < 5 || n > INT_MAX) return -1;
        if (n > (uint32_t)limit) return -2;
        if (n > end - pos) return -4;
        /* Stay within stdio's buffer for small documents. Skip large bodies
         * without allocating a buffer proportional to the declared length. */
        uint8_t small[1024];
        if (n - 5 <= sizeof small) {
            if (fread(small, 1, n - 5, file) != n - 5) return ferror(file) ? -6 : -4;
        } else {
#ifdef _WIN32
            if (_fseeki64(file, n - 5, SEEK_CUR)) return -6;
#else
            if (fseeko(file, n - 5, SEEK_CUR)) return -6;
#endif
        }
        int terminator = fgetc(file);
        if (terminator == EOF) return ferror(file) ? -6 : -4;
        if (terminator != 0) return -1;
        pos += n;
        count++;
    }
    if (fgetc(file) != EOF || ferror(file)) return -6;
    *records = count;
    *length = end;
    return 1;
}

API int xl_bson_reader_archive(const char *path, int limit, void **result, int64_t *count, int64_t *size)
{
    if (!result || !count || !size) return -1;
    *result = NULL;
    *size = *count = 0;
    if (!path || !*path || limit < 5 || limit > (1 << 30)) return -1;
    FILE *file = NULL;
#ifdef _WIN32
    wchar_t *wide = mongo_stream_path(path);
    if (!wide) return -6;
    file = _wfsopen(wide, L"rb", _SH_DENYWR);
    free(wide);
#else
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) {
        file = fdopen(fd, "rb");
        if (!file) close(fd);
    }
#endif
    if (!file) return -6;
    int64_t records = 0, length = 0;
    int status = mongo_archive_frames(file, limit, &records, &length);
    if (status != 1) {
        fclose(file);
        return status;
    }
    xbytesview empty = {0};
    MongoBsonInput *input = xl_bson_reader_open(empty, 1, limit);
    if (!input) {
        fclose(file);
        return -5;
    }
#ifdef _WIN32
    /* Keep the write-denying guard. The SDK's path constructor uses narrow
     * strings in its own CRT. The wide path stays on the bounded adapter. */
    bool ascii = true;
    for (const unsigned char *p = (const unsigned char *)path; *p; p++)
        if (*p >= 128) ascii = false;
    if (ascii) {
        bson_error_t error = {0};
        input->reader = bson_reader_new_from_file(path, &error);
        input->guard = file;
    } else if (mongo_stream_position(file, 0)) {
        input->file = file;
    } else {
        fclose(file);
    }
#else
    /* Do not reopen a POSIX pathname. Keep the exact inode we inspected.
     * Close stdio before positioning the duplicate so no input buffer can
     * change the shared file offset after the driver has begun to read. */
    int copy = fcntl(fileno(file), F_DUPFD_CLOEXEC, 0);
    fclose(file);
    if (copy >= 0) {
        if (lseek(copy, 0, SEEK_SET) == 0)
            input->reader = bson_reader_new_from_fd(copy, true);
        if (!input->reader) close(copy);
    }
#endif
    if (input->reader) {
        input->driver_file = true;
        input->received = length;
    } else if (!input->file) {
        xl_bson_reader_close(input);
        return -6;
    }
    *count = records;
    *size = length;
    *result = input;
    return 1;
}


API void *xl_bson_reader_fd(int fd, int limit)
{
    xbytesview empty = {0};
    MongoBsonInput *input = xl_bson_reader_open(empty, 1, limit);
    if (!input) return NULL;
    input->fd = mongo_input_copy_fd(fd);
    if (input->fd >= 0) return input;
    xl_bson_reader_close(input);
    return NULL;
}

API void *xl_bson_reader_take_fd(int fd, int limit)
{
    MongoBsonInput *input = xl_bson_reader_fd(fd, limit);
    if (input) input->source = (MongoInputSource){fd, true};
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
    if (input->fd >= 0) {
        got = (int)mongo_input_read_fd(&input->fd, data, length);
        if (got < 0) {
            input->error = -6;
            return -1;
        }
    } else if (input->file) {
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

/* A libbson handle may outlive the synchronous callback and its userdata. */
static ssize_t mongo_stream_detached(void *handle, void *data, size_t length)
{
    (void)handle;
    (void)data;
    (void)length;
    return -1;
}

API bool xl_bson_reader_switch(void *handle)
{
    MongoBsonInput *input = handle;
    if (!input || input->owned || input->driver_file || input->file || input->fd >= 0 || input->read ||
        input->error || input->remaining || input->prefix || input->received != input->consumed)
        return false;
    /* The upstream handle caches EOF. A fresh one starts on the next read.
     * The adapter owns the cumulative byte position and document limit. */
    if (input->reader) bson_reader_destroy(input->reader);
    input->reader = NULL;
    return true;
}

API int xl_bson_reader_next(void *handle, void *target, XlBsonRead read, void *user)
{
    MongoBsonInput *input = handle;
    if (input->error) return input->error;
    if (!input->owned && !input->driver_file && !input->file && input->fd < 0 && !read) return -3;
    // bson_reader_new_from_handle reads immediately. Bind the synchronous
    // callback before constructing the reader and forget it on every return.
    input->read = read;
    input->user = user;
    if (!input->reader) {
        input->reader = bson_reader_new_from_handle(input, mongo_stream_fill, NULL);
        if (input->reader) bson_reader_set_destroy_func(input->reader, mongo_stream_release);
    } else if (!input->owned && !input->driver_file) {
        bson_reader_set_read_func(input->reader, mongo_stream_fill);
    }
    bool eof = false;
    const bson_t *doc = input->reader ? bson_reader_read(input->reader, &eof) : NULL;
    if (input->reader && !input->owned && !input->driver_file)
        bson_reader_set_read_func(input->reader, mongo_stream_detached);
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
    if (input->owned && input->reader && !input->error && input->consumed <= INT_MAX)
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
    MongoInputSource source;
    char *owned;
    size_t size;
    int capacity;
    XlBsonRead read;
    void *user;
    bool bad_chunk, eof;
    bson_error_t error;
#ifdef _WIN32
    FILE *file;
    int fd;
    bool owns_fd;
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
    if (input->owns_fd) mongo_input_close_fd(input->fd);
#endif
    if (input->source.taken) mongo_input_close_fd(input->source.fd);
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
    bson_error_clear(&input->error);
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

API void *xl_json_reader_fd(int fd)
{
    MongoJsonInput *input = calloc(1, sizeof(*input));
    if (!input) return NULL;
    int copy = mongo_input_copy_fd(fd);
    if (copy < 0) {
        free(input);
        return NULL;
    }
#ifdef _WIN32
    /* A descriptor from the binding's CRT may be unrelated to the same
     * integer in the driver DLL. Keep the descriptor in this module. */
    input->fd = copy;
    input->owns_fd = true;
    input->reader = bson_json_reader_new(&input->fd, mongo_input_read_fd, NULL, true, 0);
#else
    input->reader = bson_json_reader_new_from_fd(copy, true);
    if (!input->reader) mongo_input_close_fd(copy);
#endif
    if (input->reader) return input;
    xl_json_reader_close(input);
    return NULL;
}

API void *xl_json_reader_take_fd(int fd)
{
    MongoJsonInput *input = xl_json_reader_fd(fd);
    if (input) input->source = (MongoInputSource){fd, true};
    return input;
}

static void *mongo_json_file(const char *path, bson_error_t *error)
{
    bson_error_reset(error);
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
        else
            mongo_file_error(error, errno);
    } else
#endif
    {
        input->reader = bson_json_reader_new_from_file(path, error);
    }
    if (input->reader) return input;
    xl_json_reader_close(input);
    return NULL;
}

API void *xl_json_reader_file(const char *path)
{
    return mongo_json_file(path, NULL);
}

API int xl_json_reader_file_status(const char *path,
                                   char *buffer, size_t capacity, void **reader,
                                   unsigned int *domain, unsigned int *code)
{
    bson_error_t error;
    *reader = mongo_json_file(path, &error);
    return mongo_file_result(&error, buffer, capacity, domain, code);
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

/* One unbuffered local file, no borrowed descriptor crosses the xlang ABI.
 * On Windows both the pinned driver and this DLL use msvcrt. */
API bool xl_mongo_file_close(void *file, bool failed)
{
    if (!file) return true;
    /* Destroy alone skips fd 0 in the pinned file driver. */
    bool ok = mongoc_stream_close(file) == 0;
    if (failed || !ok) mongoc_stream_failed(file);
    else mongoc_stream_destroy(file);
    return ok;
}

API int64_t xl_mongo_file_size(void *file)
{
    if (!file) return -1;
    mongoc_stream_t *base = mongoc_stream_get_base_stream(file);
    int fd = mongoc_stream_file_get_fd((mongoc_stream_file_t *)base);
#ifdef _WIN32
    struct _stat64 st;
    if (fd < 0 || _fstat64(fd, &st) || (st.st_mode & _S_IFMT) != _S_IFREG) return -1;
#else
    struct stat st;
    if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode)) return -1;
#endif
    return st.st_size;
}

API void *xl_mongo_file_open(const char *path, bool create_new)
{
    if (!path || !*path || !mongo_initialize()) return NULL;
    mongoc_stream_t *file = NULL;
#ifdef _WIN32
    int flags = _O_BINARY | _O_NOINHERIT | (create_new ? _O_WRONLY | _O_CREAT | _O_EXCL : _O_RDONLY);
    int mode = _S_IREAD | _S_IWRITE;
    const unsigned char *p = (const unsigned char *)path;
    while (*p && *p < 128) ++p;
    if (!*p) {
        file = mongoc_stream_file_new_for_path(path, flags, mode);
    } else {
        wchar_t *wide = mongo_stream_path(path);
        if (!wide) return NULL;
        int fd = _wsopen(wide, flags, _SH_DENYNO, mode);
        free(wide);
        if (fd < 0) return NULL;
        file = mongoc_stream_file_new(fd);
        if (!file) _close(fd);
    }
#else
    /* O_NONBLOCK keeps an accidental FIFO from waiting for a writer. */
    if (create_new) {
        int fd = open(path, O_CLOEXEC | O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0) return NULL;
        file = mongoc_stream_file_new(fd);
        if (!file) close(fd);
    } else {
        file = mongoc_stream_file_new_for_path(path, O_CLOEXEC | O_RDONLY | O_NONBLOCK, 0);
    }
#endif
    if (xl_mongo_file_size(file) < 0) {
        xl_mongo_file_close(file, true);
        return NULL;
    }
    return file;
}

API bool xl_mongo_file_flush(void *file)
{
    return file && mongoc_stream_flush(file) == 0;
}

API void *xl_mongo_parts_open(int count, bool writing)
{
    if (count < 1 || count > 1024) return NULL;
    MongoParts *batch = calloc(1, sizeof(*batch) + (size_t)count * sizeof(mongoc_iovec_t));
    if (!batch) return NULL;
    batch->count = count;
    batch->writing = writing;
    return batch;
}

API void xl_mongo_parts_close(void *handle)
{
    MongoParts *batch = handle;
    if (!batch) return;
    for (int i = 0; i < batch->used; i++) free(batch->vectors[i].iov_base);
    free(batch);
}

API bool xl_mongo_parts_add(void *handle, int length, xbytesview data)
{
    MongoParts *batch = handle;
    if (!batch || batch->submitted || batch->added == batch->count || length < 0 ||
        (size_t)length > (1u << 26) - batch->total ||
        data.Size != (batch->writing ? (size_t)length : 0) || (data.Size && !data.Data)) return false;
    /* A zero-length read stops Windows file readv before the next span. */
    if (length) {
        mongoc_iovec_t *v = &batch->vectors[batch->used];
        v->iov_base = calloc((size_t)length, 1);
        if (!v->iov_base) return false;
        v->iov_len = length;
        if (batch->writing) memcpy(v->iov_base, data.Data, data.Size);
        batch->used++;
        batch->total += (size_t)length;
    }
    batch->added++;
    return true;
}

void mongo_parts_limit(MongoParts *batch, size_t left)
{
    for (int i = 0; i < batch->used; i++) {
        mongoc_iovec_t *v = &batch->vectors[i];
        if (v->iov_len > left) v->iov_len = left;
        left -= v->iov_len;
    }
}

API int xl_mongo_parts_transfer(void *file, void *handle)
{
    MongoParts *batch = handle;
    if (!file || !batch || batch->submitted || batch->count != batch->added) return -1;
    batch->submitted = true;
    if (!batch->used) return 0;
    ssize_t n = batch->writing
        ? mongoc_stream_writev(file, batch->vectors, (size_t)batch->used, -1)
        : mongoc_stream_readv(file, batch->vectors, (size_t)batch->used, 1, -1);
    /* A short Windows write can omit the partial last span from n. Do
     * not retry from this count. The caller must discard the output. */
    if (n < 0 || (size_t)n > batch->total || (batch->writing && (size_t)n != batch->total)) return -1;
    if (!batch->writing) mongo_parts_limit(batch, (size_t)n);
    return (int)n;
}

API xbytesview xl_mongo_parts_view(void *handle, int index)
{
    MongoParts *batch = handle;
    if (!batch || !batch->submitted || batch->writing || index < 0 || index >= batch->used)
        return (xbytesview){0};
    mongoc_iovec_t *v = &batch->vectors[index];
    return (xbytesview){(const uint8_t *)v->iov_base, v->iov_len};
}
