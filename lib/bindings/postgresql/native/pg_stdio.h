#ifndef XLANG_PG_STDIO_H
#define XLANG_PG_STDIO_H

#include "pg_binding.h"

typedef struct xl_pg_print_options {
    int header;
    int align;
    int standard;
    int html;
    int expanded;
    int pager;
    const char *field_separator;
    const char *table_options;
    const char *caption;
} xl_pg_print_options;

XL_PG_API int xl_pg_open_output(const char *path, int append, void **output);
XL_PG_API void *xl_pg_standard_output(int error_stream);
XL_PG_API int xl_pg_output_status(void *output);
XL_PG_API int xl_pg_flush_output(void *output);
XL_PG_API int xl_pg_close_output(void *output);
XL_PG_API void xl_pg_trace(void *connection, void *output);
XL_PG_API int xl_pg_print(void *result, void *output, const xl_pg_print_options *options,
                          const char *const *names, int name_count);
XL_PG_API int xl_pg_display_tuples(void *result, void *output, int align,
                                   const char *separator, int header, int quiet);
XL_PG_API int xl_pg_print_tuples(void *result, void *output, int header, int terse, int width);

#endif
