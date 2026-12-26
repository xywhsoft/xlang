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

XL_PG_API unsigned int xl_pg_atooid(const char *text);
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
XL_PG_API xstrview xl_pg_text_cell(void *result, int row, int column);
XL_PG_API xbytesview xl_pg_cell(void *result, int row, int column);
XL_PG_API int xl_pg_put_copy_data(void *connection, const char *data, size_t size);
XL_PG_API int xl_pg_get_copy_data(void *connection, int async, void **data);
XL_PG_API int xl_pg_put_copy_end(void *connection, const char *error, int has_error);
XL_PG_API int xl_pg_legacy_cancel(void *request, char *error, size_t capacity);
XL_PG_API int xl_pg_legacy_get_copy_line(void *connection, char *buffer, size_t length);
XL_PG_API int xl_pg_legacy_get_copy_line_async(void *connection, char *buffer, size_t length);
XL_PG_API int xl_pg_legacy_put_copy_bytes(void *connection, const char *buffer, size_t length);
XL_PG_API const char *xl_pg_notify_channel(void *notification);
XL_PG_API const char *xl_pg_notify_payload(void *notification);
XL_PG_API int xl_pg_notify_pid(void *notification);

XL_PG_API void *xl_pg_connect_params(const char *const *keywords, const char *const *values,
                                    int count, int expand_dbname);
XL_PG_API void *xl_pg_connect_start_params(const char *const *keywords, const char *const *values,
                                          int count, int expand_dbname);
XL_PG_API int xl_pg_ping_params(const char *const *keywords, const char *const *values,
                               int count, int expand_dbname);
typedef struct xl_pg_login_options {
    const char *host;
    const char *port;
    const char *options;
    const char *tty;
    const char *database;
    const char *user;
    const char *password;
} xl_pg_login_options;
XL_PG_API void *xl_pg_legacy_login(const xl_pg_login_options *options);
XL_PG_API int xl_pg_mb_length(const char *bytes, size_t length, int encoding);
XL_PG_API int xl_pg_mb_length_bounded(const char *bytes, size_t length, int encoding);
XL_PG_API int xl_pg_display_width(const char *bytes, size_t length, int encoding);
XL_PG_API int xl_pg_parse_conninfo(const char *text, void **list, void **error);
XL_PG_API void *xl_pg_option_next(void *option);
XL_PG_API xstrview xl_pg_option_keyword(void *option);
XL_PG_API xstrview xl_pg_option_environment(void *option);
XL_PG_API xstrview xl_pg_option_compiled(void *option);
XL_PG_API xstrview xl_pg_option_value(void *option);
XL_PG_API xstrview xl_pg_option_label(void *option);
XL_PG_API xstrview xl_pg_option_display(void *option);
XL_PG_API int xl_pg_option_display_size(void *option);
XL_PG_API xstrview xl_pg_parameter_status(void *connection, const char *name);
XL_PG_API int xl_pg_escape_string(void *connection, const char *text, size_t size, void **result, size_t *length);
XL_PG_API int xl_pg_escape_string_legacy(const char *text, size_t size, void **result, size_t *length);
XL_PG_API int xl_pg_escape_bytea(void *connection, const char *data, size_t size, void **result, size_t *length);
XL_PG_API int xl_pg_escape_bytea_legacy(const char *data, size_t size, void **result, size_t *length);
XL_PG_API int xl_pg_unescape_bytea(const char *text, void **result, size_t *length);
XL_PG_API void xl_pg_free_local(void *data);
XL_PG_API void *xl_pg_register_thread_lock(void *handler);
XL_PG_API int xl_pg_call_thread_lock(void *handler, int acquire);

typedef struct xl_pg_fast_arg {
    const char *data;
    int data_size;
    int integer_length;
    int integer;
} xl_pg_fast_arg;

XL_PG_API int xl_pg_fast_path_integer(void *connection, uint32_t oid,
                                      const xl_pg_fast_arg *arguments, int count,
                                      int *value, void **result, int *length);
XL_PG_API int xl_pg_fast_path_bytes(void *connection, uint32_t oid, char *output, size_t capacity,
                                    const xl_pg_fast_arg *arguments, int count,
                                    void **result, int *length);

#endif
