#include "pg_binding.h"

#include <libpq-fe.h>

#if defined(_WIN32) && defined(__GNUC__)
/* MinGW ld can misclassify the appended export as data when linking directly
 * to libpq.dll. Force an IAT load instead of an ASLR-sensitive rel32 fixup. */
extern __declspec(dllimport) __typeof__(PQfnBounded) PQfnBounded;
#endif

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned int xl_pg_atooid(const char *text)
{
    return atooid(text);
}

static pgthreadlock_t thread_lock_function(void *opaque)
{
    pgthreadlock_t handler = NULL;
    _Static_assert(sizeof(handler) == sizeof(opaque), "libpq thread lock pointer width");
    memcpy(&handler, &opaque, sizeof(handler));
    return handler;
}

void *xl_pg_register_thread_lock(void *handler)
{
    pgthreadlock_t previous = PQregisterThreadLock(thread_lock_function(handler));
    void *opaque = NULL;
    memcpy(&opaque, &previous, sizeof(opaque));
    return opaque;
}

int xl_pg_call_thread_lock(void *handler, int acquire)
{
    pgthreadlock_t lock = thread_lock_function(handler);
    if (!lock)
        return 0;
    lock(acquire);
    return 1;
}

void *xl_pg_exec_text(void *connection, const char *sql,
                      const char *const *parameters, int count)
{
    return PQexecParams(connection, sql, count, NULL, parameters, NULL, NULL, 0);
}

const char *xl_pg_error_field(void *result, int field)
{
    const char *text = PQresultErrorField(result, field);
    return text ? text : "";
}

enum { LOCAL_PARAMS = 16, MAX_PARAMS = 65535 };

static int fast_path(void *connection, uint32_t oid, void *output, int capacity, int result_is_int,
                     const xl_pg_fast_arg *arguments, int count, void **result, int *length)
{
    *result = NULL;
    *length = 0;
    if (count < 0 || count > MAX_PARAMS || (count > 0 && !arguments))
        return -1;

    PQArgBlock local[LOCAL_PARAMS];
    PQArgBlock *args = local;
    if (count > LOCAL_PARAMS) {
        args = malloc((size_t)count * sizeof(*args));
        if (!args)
            return -1;
    }
    for (int i = 0; i < count; ++i) {
        const xl_pg_fast_arg *input = &arguments[i];
        args[i] = (PQArgBlock){0};
        if (input->integer_length == 0) {
            args[i].len = input->data_size;
            _Static_assert(sizeof(args[i].u.ptr) == sizeof(input->data), "libpq fast-path pointer width");
            memcpy(&args[i].u.ptr, &input->data, sizeof(args[i].u.ptr));
        } else {
            args[i].len = input->integer_length;
            args[i].isint = 1;
            args[i].u.integer = input->integer;
        }
    }

    int fnid = 0;
    _Static_assert(sizeof(fnid) == sizeof(oid), "libpq fast-path OID width");
    memcpy(&fnid, &oid, sizeof(fnid));
    *result = PQfnBounded(connection, fnid, output, capacity, length, result_is_int,
                          count > 0 ? args : NULL, count);
    if (args != local)
        free(args);
    return 0;
}

int xl_pg_fast_path_integer(void *connection, uint32_t oid,
                            const xl_pg_fast_arg *arguments, int count,
                            int *value, void **result, int *length)
{
    *value = 0;
    return fast_path(connection, oid, value, sizeof(*value), 1, arguments, count, result, length);
}

int xl_pg_fast_path_bytes(void *connection, uint32_t oid, char *output, size_t capacity,
                          const xl_pg_fast_arg *arguments, int count, void **result, int *length)
{
    if (capacity > INT_MAX) {
        *result = NULL;
        *length = 0;
        return -2;
    }
    return fast_path(connection, oid, output, (int)capacity, 0, arguments, count, result, length);
}

typedef struct {
    const char **values;
    int *lengths;
    int *formats;
    Oid *types;
    void *heap;
    const char *local_values[LOCAL_PARAMS];
    int local_lengths[LOCAL_PARAMS];
    int local_formats[LOCAL_PARAMS];
    Oid local_types[LOCAL_PARAMS];
} parameter_arrays;

static int unpack_parameters(const xl_pg_parameter *parameters, int count, parameter_arrays *arrays)
{
    if (count < 0 || count > MAX_PARAMS || (count && !parameters))
        return 0;
    arrays->heap = NULL;
    if (count <= LOCAL_PARAMS) {
        arrays->values = arrays->local_values;
        arrays->lengths = arrays->local_lengths;
        arrays->formats = arrays->local_formats;
        arrays->types = arrays->local_types;
    } else {
        _Static_assert(_Alignof(char *) >= _Alignof(int) && _Alignof(int) == _Alignof(Oid),
                       "libpq parameter array alignment");
        arrays->heap = malloc((size_t)count * (sizeof(char *) + 2 * sizeof(int) + sizeof(Oid)));
        if (!arrays->heap)
            return 0;
        arrays->values = arrays->heap;
        arrays->lengths = (int *)(arrays->values + count);
        arrays->formats = arrays->lengths + count;
        arrays->types = (Oid *)(arrays->formats + count);
    }
    for (int i = 0; i < count; ++i) {
        const xl_pg_parameter *parameter = parameters + i;
        const char *binary = parameter->binary_length ? parameter->binary : "";
        arrays->values[i] = parameter->present ? (parameter->format ? binary : parameter->text) : NULL;
        arrays->lengths[i] = parameter->format ? parameter->binary_length : 0;
        arrays->formats[i] = parameter->format;
        arrays->types[i] = parameter->type;
    }
    return 1;
}

int xl_pg_exec_params(void *connection, const char *sql, const xl_pg_parameter *parameters,
                      int count, int result_format, void **result)
{
    parameter_arrays arrays;
    *result = NULL;
    if (!unpack_parameters(parameters, count, &arrays))
        return -1;
    *result = PQexecParams(connection, sql, count, arrays.types, arrays.values, arrays.lengths, arrays.formats, result_format);
    free(arrays.heap);
    return 0;
}

int xl_pg_exec_prepared(void *connection, const char *name, const xl_pg_parameter *parameters,
                        int count, int result_format, void **result)
{
    parameter_arrays arrays;
    *result = NULL;
    if (!unpack_parameters(parameters, count, &arrays))
        return -1;
    *result = PQexecPrepared(connection, name, count, arrays.values, arrays.lengths, arrays.formats, result_format);
    free(arrays.heap);
    return 0;
}

int xl_pg_send_params(void *connection, const char *sql, const xl_pg_parameter *parameters,
                      int count, int result_format)
{
    parameter_arrays arrays;
    if (!unpack_parameters(parameters, count, &arrays))
        return -1;
    int result = PQsendQueryParams(connection, sql, count, arrays.types, arrays.values, arrays.lengths, arrays.formats, result_format);
    free(arrays.heap);
    return result;
}

int xl_pg_send_prepared(void *connection, const char *name, const xl_pg_parameter *parameters,
                        int count, int result_format)
{
    parameter_arrays arrays;
    if (!unpack_parameters(parameters, count, &arrays))
        return -1;
    int result = PQsendQueryPrepared(connection, name, count, arrays.values, arrays.lengths, arrays.formats, result_format);
    free(arrays.heap);
    return result;
}

void *xl_pg_prepare(void *connection, const char *name, const char *sql, const uint32_t *types, int count)
{
    return PQprepare(connection, name, sql, count, types);
}

int xl_pg_send_prepare(void *connection, const char *name, const char *sql, const uint32_t *types, int count)
{
    return PQsendPrepare(connection, name, sql, count, types);
}

static xstrview string_view(const char *text)
{
    return (xstrview){text, text ? strlen(text) : 0};
}

xstrview xl_pg_diagnostic(void *result, int field)
{
    return string_view(PQresultErrorField(result, field));
}

xbytesview xl_pg_cell(void *result, int row, int column)
{
    if (PQgetisnull(result, row, column))
        return (xbytesview){NULL, 0};
    return (xbytesview){(const unsigned char *)PQgetvalue(result, row, column),
                        (size_t)PQgetlength(result, row, column)};
}

// PQsetvalue can store embedded NULs even in a locally built text column.
// Preserve libpq's reported byte count and distinguish NULL from empty text.
xstrview xl_pg_text_cell(void *result, int row, int column)
{
    xbytesview value = xl_pg_cell(result, row, column);
    return (xstrview){(const char *)value.Data, value.Size};
}

int xl_pg_put_copy_data(void *connection, const char *data, size_t size)
{
    if (size > INT_MAX)
        return -1;
    return PQputCopyData(connection, data, (int)size);
}

int xl_pg_get_copy_data(void *connection, int async, void **data)
{
    char *buffer = NULL;
    int status = PQgetCopyData(connection, &buffer, async);
    *data = buffer;
    return status;
}

int xl_pg_put_copy_end(void *connection, const char *error, int has_error)
{
    return PQputCopyEnd(connection, has_error ? error : NULL);
}

int xl_pg_legacy_cancel(void *request, char *error, size_t capacity)
{
    if (capacity > INT_MAX || (capacity && !error))
        return 0;
    /* PQcancel may read its diagnostic buffer after writing an error. */
    char discarded = '\0';
    if (capacity == 0)
        return PQcancel(request, &discarded, 1);
    return PQcancel(request, error, (int)capacity);
}

int xl_pg_legacy_get_copy_line(void *connection, char *buffer, size_t length)
{
    if (length > INT_MAX || (length && !buffer))
        return EOF;
    return PQgetline(connection, buffer, (int)length);
}

int xl_pg_legacy_get_copy_line_async(void *connection, char *buffer, size_t length)
{
    if (length > INT_MAX || (length && !buffer))
        return -1;
    char unused;
    return PQgetlineAsync(connection, length ? buffer : &unused, (int)length);
}

int xl_pg_legacy_put_copy_bytes(void *connection, const char *buffer, size_t length)
{
    if (length > INT_MAX || (length && !buffer))
        return EOF;
    return PQputnbytes(connection, length ? buffer : "", (int)length);
}

const char *xl_pg_notify_channel(void *notification)
{
    return ((const PGnotify *)notification)->relname;
}

const char *xl_pg_notify_payload(void *notification)
{
    return ((const PGnotify *)notification)->extra;
}

int xl_pg_notify_pid(void *notification)
{
    return ((const PGnotify *)notification)->be_pid;
}

static int terminated_options(const char *const *keywords, const char *const *values, int count)
{
    return count > 0 && keywords && values && !keywords[count - 1] && !values[count - 1];
}

void *xl_pg_connect_params(const char *const *keywords, const char *const *values, int count, int expand_dbname)
{
    if (!terminated_options(keywords, values, count))
        return NULL;
    return PQconnectdbParams(keywords, values, expand_dbname);
}

void *xl_pg_connect_start_params(const char *const *keywords, const char *const *values, int count, int expand_dbname)
{
    if (!terminated_options(keywords, values, count))
        return NULL;
    return PQconnectStartParams(keywords, values, expand_dbname);
}

int xl_pg_ping_params(const char *const *keywords, const char *const *values, int count, int expand_dbname)
{
    if (!terminated_options(keywords, values, count))
        return PQPING_NO_ATTEMPT;
    return PQpingParams(keywords, values, expand_dbname);
}

void *xl_pg_legacy_login(const xl_pg_login_options *options)
{
    if (!options)
        return NULL;
    return PQsetdbLogin(options->host, options->port, options->options, options->tty,
                        options->database, options->user, options->password);
}

/* In the pinned libpq versions these routines inspect at most four bytes. */
enum { ENCODING_PREFIX_SIZE = 4 };

static const char *encoding_prefix(const char *bytes, size_t length, char padded[ENCODING_PREFIX_SIZE])
{
    if (!bytes && length)
        return NULL;
    if (length >= ENCODING_PREFIX_SIZE)
        return bytes;
    if (length)
        memcpy(padded, bytes, length);
    return padded;
}

int xl_pg_mb_length(const char *bytes, size_t length, int encoding)
{
    char padded[ENCODING_PREFIX_SIZE] = {0};
    const char *prefix = encoding_prefix(bytes, length, padded);
    return prefix ? PQmblen(prefix, encoding) : -1;
}

int xl_pg_mb_length_bounded(const char *bytes, size_t length, int encoding)
{
    char padded[ENCODING_PREFIX_SIZE] = {0};
    const char *prefix = encoding_prefix(bytes, length, padded);
    return prefix ? PQmblenBounded(prefix, encoding) : -1;
}

int xl_pg_display_width(const char *bytes, size_t length, int encoding)
{
    char padded[ENCODING_PREFIX_SIZE] = {0};
    const char *prefix = encoding_prefix(bytes, length, padded);
    return prefix ? PQdsplen(prefix, encoding) : -1;
}

int xl_pg_parse_conninfo(const char *text, void **list, void **error)
{
    char *message = NULL;
    *list = PQconninfoParse(text, &message);
    *error = message;
    return *list ? 0 : -1;
}

void *xl_pg_option_next(void *option)
{
    return (PQconninfoOption *)option + 1;
}

xstrview xl_pg_option_keyword(void *option)
{
    return string_view(((const PQconninfoOption *)option)->keyword);
}

xstrview xl_pg_option_environment(void *option)
{
    return string_view(((const PQconninfoOption *)option)->envvar);
}

xstrview xl_pg_option_compiled(void *option)
{
    return string_view(((const PQconninfoOption *)option)->compiled);
}

xstrview xl_pg_option_value(void *option)
{
    return string_view(((const PQconninfoOption *)option)->val);
}

xstrview xl_pg_option_label(void *option)
{
    return string_view(((const PQconninfoOption *)option)->label);
}

xstrview xl_pg_option_display(void *option)
{
    return string_view(((const PQconninfoOption *)option)->dispchar);
}

int xl_pg_option_display_size(void *option)
{
    return ((const PQconninfoOption *)option)->dispsize;
}

xstrview xl_pg_parameter_status(void *connection, const char *name)
{
    return string_view(PQparameterStatus(connection, name));
}

static char *new_escape_buffer(size_t size)
{
    if (size > (SIZE_MAX - 1) / 2)
        return NULL;
    return malloc(size * 2 + 1);
}

int xl_pg_escape_string(void *connection, const char *text, size_t size, void **result, size_t *length)
{
    *result = NULL;
    *length = 0;
    char *escaped = new_escape_buffer(size);
    if (!escaped)
        return -1;
    int error = 0;
    size_t escaped_size = PQescapeStringConn(connection, escaped, text, size, &error);
    if (error) {
        free(escaped);
        return error;
    }
    *result = escaped;
    *length = escaped_size;
    return 0;
}

int xl_pg_escape_string_legacy(const char *text, size_t size, void **result, size_t *length)
{
    *length = 0;
    char *escaped = new_escape_buffer(size);
    *result = escaped;
    if (!escaped)
        return -1;
    *length = PQescapeString(escaped, text, size);
    return 0;
}

int xl_pg_escape_bytea(void *connection, const char *data, size_t size, void **result, size_t *length)
{
    *length = 0;
    *result = PQescapeByteaConn(connection, (const unsigned char *)data, size, length);
    return *result ? 0 : -1;
}

int xl_pg_escape_bytea_legacy(const char *data, size_t size, void **result, size_t *length)
{
    *length = 0;
    *result = PQescapeBytea((const unsigned char *)data, size, length);
    return *result ? 0 : -1;
}

int xl_pg_unescape_bytea(const char *text, void **result, size_t *length)
{
    *length = 0;
    *result = PQunescapeBytea((const unsigned char *)text, length);
    return *result ? 0 : -1;
}

void xl_pg_free_local(void *data)
{
    free(data);
}
