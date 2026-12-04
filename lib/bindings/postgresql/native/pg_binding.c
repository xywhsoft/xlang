#include "pg_binding.h"

#include <libpq-fe.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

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

xstrview xl_pg_diagnostic(void *result, int field)
{
    const char *text = PQresultErrorField(result, field);
    return (xstrview){text, text ? strlen(text) : 0};
}

xbytesview xl_pg_cell(void *result, int row, int column)
{
    if (PQgetisnull(result, row, column))
        return (xbytesview){NULL, 0};
    return (xbytesview){(const unsigned char *)PQgetvalue(result, row, column),
                        (size_t)PQgetlength(result, row, column)};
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
