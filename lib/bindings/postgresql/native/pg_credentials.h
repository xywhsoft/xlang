#ifndef XLANG_PG_CREDENTIALS_H
#define XLANG_PG_CREDENTIALS_H

#include "pg_observers.h"

typedef struct xl_pg_ssl_password_view xl_pg_ssl_password_view;
typedef int (*xl_pg_ssl_password_handler)(xl_pg_ssl_password_view *, void *);

XL_PG_API void *xl_pg_encrypt_password(void *connection, const char *password,
                                      const char *user, const char *algorithm, int has_algorithm);
XL_PG_API void *xl_pg_get_ssl_password_hook(void);
XL_PG_API int xl_pg_set_ssl_password_hook(void *hook);
XL_PG_API int xl_pg_default_ssl_password(void *connection, char *buffer, size_t capacity);
XL_PG_API int xl_pg_begin_ssl_password_scope(xl_pg_ssl_password_handler handler,
                                             void *user, const xl_pg_callback_owner *owner, void **scope);
XL_PG_API int xl_pg_end_ssl_password_scope(void *scope);
XL_PG_API int xl_pg_ssl_password_capacity(xl_pg_ssl_password_view *view);
XL_PG_API int xl_pg_ssl_password_write(xl_pg_ssl_password_view *view, const char *data, size_t length);
XL_PG_API int xl_pg_ssl_password_use_default(xl_pg_ssl_password_view *view);
XL_PG_API void *xl_pg_ssl_password_conninfo(xl_pg_ssl_password_view *view);

#endif
