#ifndef XLANG_PG_BINDING_H
#define XLANG_PG_BINDING_H

#include <stddef.h>
#include <stdint.h>
#include "__xl_runtime/xrt_decl.h"

#if defined(_WIN32) && defined(XL_PG_BUILD_DLL)
#define XL_PG_API __declspec(dllexport)
#elif defined(__GNUC__)
#define XL_PG_API __attribute__((visibility("default")))
#else
#define XL_PG_API
#endif

XL_PG_API void *xl_pg_exec_text(void *connection, const char *sql,
                               const char *const *parameters, int count);
XL_PG_API const char *xl_pg_error_field(void *result, int field);

typedef struct xl_pg_parameter {
    const char *text;
    const char *binary;
    int binary_length;
    int format;
    int present;
    unsigned int type;
} xl_pg_parameter;

XL_PG_API int xl_pg_exec_params(void *connection, const char *sql, const xl_pg_parameter *parameters,
                               int count, int result_format, void **result);
XL_PG_API int xl_pg_exec_prepared(void *connection, const char *name, const xl_pg_parameter *parameters,
                                 int count, int result_format, void **result);
XL_PG_API int xl_pg_send_params(void *connection, const char *sql, const xl_pg_parameter *parameters,
                                int count, int result_format);
XL_PG_API int xl_pg_send_prepared(void *connection, const char *name, const xl_pg_parameter *parameters,
                                  int count, int result_format);
XL_PG_API void *xl_pg_prepare(void *connection, const char *name, const char *sql, const uint32_t *types, int count);
XL_PG_API int xl_pg_send_prepare(void *connection, const char *name, const char *sql, const uint32_t *types, int count);
XL_PG_API xstrview xl_pg_diagnostic(void *result, int field);
XL_PG_API xbytesview xl_pg_cell(void *result, int row, int column);
XL_PG_API int xl_pg_put_copy_data(void *connection, const char *data, size_t size);
XL_PG_API int xl_pg_get_copy_data(void *connection, int async, void **data);
XL_PG_API int xl_pg_put_copy_end(void *connection, const char *error, int has_error);
XL_PG_API const char *xl_pg_notify_channel(void *notification);
XL_PG_API const char *xl_pg_notify_payload(void *notification);
XL_PG_API int xl_pg_notify_pid(void *notification);

#endif
