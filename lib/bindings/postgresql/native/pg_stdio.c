#include "pg_stdio.h"

#include <libpq-fe.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif

int xl_pg_open_output(const char *path, int append, void **output)
{
    *output = NULL;
    if (!path)
        return EINVAL;
#ifdef _WIN32
    int characters = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!characters)
        return EINVAL;
    wchar_t *wide = malloc((size_t)characters * sizeof(*wide));
    if (!wide)
        return ENOMEM;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, characters)) {
        free(wide);
        return EINVAL;
    }
    FILE *stream = _wfopen(wide, append ? L"ab" : L"wb");
    int status = stream ? 0 : errno;
    free(wide);
#else
    FILE *stream = fopen(path, append ? "ab" : "wb");
    int status = stream ? 0 : errno;
#endif
    *output = stream;
    return status;
}

void *xl_pg_standard_output(int error_stream)
{
    return error_stream ? stderr : stdout;
}

int xl_pg_output_status(void *output)
{
    if (!output)
        return EINVAL;
    return ferror(output) ? EIO : 0;
}

int xl_pg_flush_output(void *output)
{
    if (!output)
        return EINVAL;
    if (fflush(output) != 0)
        return errno ? errno : EIO;
    return xl_pg_output_status(output);
}

int xl_pg_close_output(void *output)
{
    if (!output)
        return EINVAL;
    int status = xl_pg_output_status(output);
    if (fclose(output) != 0)
        return errno ? errno : EIO;
    return status;
}

void xl_pg_trace(void *connection, void *output)
{
    PQtrace(connection, output);
}

static int validate_result(const PGresult *result, FILE *output)
{
    if (!result || !output)
        return EINVAL;
    int columns = PQnfields(result);
    for (int i = 0; i < columns; ++i) {
        if (PQfformat(result, i) != 0 || !PQfname(result, i))
            return EINVAL;
    }
    return xl_pg_output_status(output);
}

int xl_pg_print(void *result, void *output, const xl_pg_print_options *options,
                 const char *const *names, int name_count)
{
    int status = validate_result(result, output);
    if (status)
        return status;
    if (!options || !options->field_separator || name_count < 0 ||
        (name_count && (!names || names[name_count - 1])))
        return EINVAL;
    int columns = PQnfields(result);
    int rows = PQntuples(result);
    size_t separator = strlen(options->field_separator);
    /* PQprint indexes flattened cells and tracks header widths as int. */
    if (columns && ((size_t)rows > (size_t)INT_MAX / (columns + (size_t)1) ||
                    separator > (size_t)(INT_MAX - 1) / (2 * (size_t)columns)))
        return EOVERFLOW;
    size_t header_room = (size_t)INT_MAX - 1 - 2 * (size_t)columns * separator;
    for (int i = 0; i < columns; ++i) {
        const char *name = PQfname(result, i);
        if (i < name_count && names[i] && names[i][0])
            name = names[i];
        else if (i < name_count && !names[i])
            name_count = i;
        size_t length = strlen(name);
        if (length > header_room)
            return EOVERFLOW;
        header_room -= length;
    }
    const PQprintOpt native = {
        (pqbool)(options->header != 0), (pqbool)(options->align != 0),
        (pqbool)(options->standard != 0), (pqbool)(options->html != 0),
        (pqbool)(options->expanded != 0), (pqbool)(options->pager != 0),
        (char *)options->field_separator, (char *)options->table_options,
        (char *)options->caption, name_count ? (char **)names : NULL,
    };
    PQprint(output, result, &native);
    return xl_pg_output_status(output);
}

int xl_pg_display_tuples(void *result, void *output, int align,
                          const char *separator, int header, int quiet)
{
    int status = validate_result(result, output);
    if (status)
        return status;
    PQdisplayTuples(result, output, align, separator, header, quiet);
    return xl_pg_output_status(output);
}

int xl_pg_print_tuples(void *result, void *output, int header, int terse, int width)
{
    int status = validate_result(result, output);
    if (status)
        return status;
    if (!terse && PQnfields(result) > (INT_MAX - 1) / 14)
        return EOVERFLOW;
    PQprintTuples(result, output, header, terse, width);
    return xl_pg_output_status(output);
}
