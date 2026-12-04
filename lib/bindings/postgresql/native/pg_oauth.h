#ifndef XLANG_PG_OAUTH_H
#define XLANG_PG_OAUTH_H

#include "pg_observers.h"

typedef struct xl_pg_oauth_view xl_pg_oauth_view;
typedef int (*xl_pg_oauth_handler)(xl_pg_oauth_view *, void *);
typedef int (*xl_pg_oauth_flow)(xl_pg_oauth_view *, int, void *);

XL_PG_API void *xl_pg_get_auth_data_hook(void);
XL_PG_API int xl_pg_set_auth_data_hook(void *hook);
XL_PG_API int xl_pg_default_auth_data_hook(int kind, void *connection, void *data);
XL_PG_API int xl_pg_begin_auth_data_scope(xl_pg_oauth_handler handler,
                                          void *user, const xl_pg_callback_owner *owner, void **scope);
XL_PG_API int xl_pg_end_auth_data_scope(void *scope);

XL_PG_API int xl_pg_oauth_kind(xl_pg_oauth_view *view);
XL_PG_API const char *xl_pg_oauth_verification_uri(xl_pg_oauth_view *view);
XL_PG_API const char *xl_pg_oauth_user_code(xl_pg_oauth_view *view);
XL_PG_API const char *xl_pg_oauth_verification_uri_complete(xl_pg_oauth_view *view);
XL_PG_API int xl_pg_oauth_expires_in(xl_pg_oauth_view *view);
XL_PG_API const char *xl_pg_oauth_openid_configuration(xl_pg_oauth_view *view);
XL_PG_API const char *xl_pg_oauth_scope(xl_pg_oauth_view *view);
XL_PG_API void *xl_pg_oauth_conninfo(xl_pg_oauth_view *view);
XL_PG_API int xl_pg_oauth_connection_socket(xl_pg_oauth_view *view);
XL_PG_API int xl_pg_oauth_use_default(xl_pg_oauth_view *view);
XL_PG_API int xl_pg_oauth_set_token(xl_pg_oauth_view *view, const char *data, size_t length);
XL_PG_API int xl_pg_oauth_set_poll_socket(xl_pg_oauth_view *view, uint64_t value);
XL_PG_API int xl_pg_oauth_start_flow(xl_pg_oauth_view *view, xl_pg_oauth_flow flow,
                                    void *user, const xl_pg_callback_owner *owner);

#endif
